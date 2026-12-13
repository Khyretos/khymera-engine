#!/usr/bin/env python3
"""Refuses an APK whose native library was built from another commit than the APK says.

The engine embeds the commit it was built from in the game's library (khy/BuildCommit.h, 10 hex digits). An APK
once went out labelled with a new commit while its library was hours old: the build step had been skipped and only
the packaging ran. build_apk.py calls check_library() before it packages; the phone install step runs this file:

  check_apk_commit.py --apk game.apk --commit b10a04365
  check_apk_commit.py --device 192.168.1.2:5555 --package com.example.game --commit b10a04365

With --device the installed APK is read on the phone itself (nothing is pulled). Exit 0: the library is that
commit's. Exit 1: it is not, with the reason on stderr.
"""
import argparse
import re
import subprocess
import sys
import zipfile

# A library with the engine in it names the stamp file it looks for (khy/BuildCommit.h); third-party ones (ogg, webp) do not,
# and carry no commit.
ENGINE_MARK = "build-stamp.txt"


def commit_in_label(label):
    """The commit a version name carries ('bumps-b10a04365' -> 'b10a04365'), or '' (a date or a tag)."""
    for part in re.split(r"[^0-9a-f]+", label.lower()):
        if len(part) >= 7 and re.search(r"[a-f]", part):
            return part
    return ""


def embedded(data, commit):
    """Is `commit` (7 to 40 hex digits) the start of the commit embedded in the library's bytes?"""
    want = commit.lower()[:10].encode()
    # The stamp is a C string of its own: hex digits, maybe "+changes", then a NUL.
    return re.search(rb"(?<![0-9a-f])" + re.escape(want) + rb"[0-9a-f]{0,%d}(\+changes)?\x00" % (10 - len(want)), data) is not None


def check_library(name, data, commit):
    """'' when `data` was built at `commit`, else what is wrong."""
    if len(commit) < 7:
        return f"'{commit}' is not a commit"
    if not embedded(data, commit):
        return f"{name} was not built from {commit} (its embedded build commit is another): rebuild the native library"
    return ""


def check_apk(path, commit):
    with zipfile.ZipFile(path) as apk:
        games = 0
        for n in apk.namelist():
            if not (n.startswith("lib/") and n.endswith(".so")):
                continue
            data = apk.read(n)
            if ENGINE_MARK.encode() not in data:
                continue
            games += 1
            wrong = check_library(n, data, commit)
            if wrong:
                return wrong
    return "" if games else f"{path}: no library with the engine in it"


def adb(device, *command):
    return subprocess.run(["adb", "-s", device, "shell", *command], capture_output=True, text=True, check=False).stdout


def check_device(device, package, commit):
    paths = [line[len("package:"):].strip() for line in adb(device, "pm", "path", package).splitlines()
             if line.startswith("package:")]
    if not paths:
        return f"{package} is not installed on {device}"
    base = paths[0]
    want = commit.lower()[:10]
    if len(want) < 7:
        return f"'{commit}' is not a commit"
    games = 0
    # Android's unzip (toybox) has no -Z1: take the names from the listing's last column.
    listing = adb(device, "unzip", "-l", base)
    for n in [w for w in listing.split() if w.startswith("lib/") and w.endswith(".so")]:
        def count(pattern):
            found = adb(device, f"unzip -p {base} {n} | grep -a -c -E '{pattern}'").strip()
            return int(found) if found.isdigit() else 0
        if not count(ENGINE_MARK.replace(".", "[.]")):
            continue
        games += 1
        if not count(f"{want}[0-9a-f]{{0,{10 - len(want)}}}"):
            return f"{n} installed on {device} was not built from {commit}"
    return "" if games else f"{package}: no library with the engine in {base}"


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--apk", default="")
    ap.add_argument("--device", default="")
    ap.add_argument("--package", default="")
    ap.add_argument("--commit", required=True)
    args = ap.parse_args()
    if bool(args.apk) == bool(args.device) or (args.device and not args.package):
        ap.error("give --apk FILE, or --device SERIAL with --package ID")
    wrong = check_apk(args.apk, args.commit) if args.apk else check_device(args.device, args.package, args.commit)
    if wrong:
        print(f"check_apk_commit: {wrong}", file=sys.stderr)
        return 1
    print(f"check_apk_commit: built from {args.commit}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
