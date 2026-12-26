#!/usr/bin/env python3
"""The Download page's list of released files, made from the files themselves.

    release_files.py v0.1.0-alpha.1 DIST > release.json        # DIST: the folder with the packages and their .sha256
    release_files.py v0.1.0-alpha.1 --github > release.json    # what the release page on GitHub offers now
    release_files.py --into docs/website release.json          # puts it in a copy of the site (preview.sh does this)

Takes the two downloads (the main one and -extras) of Windows and Linux and stops when one is missing. In a folder, each
file's SHA-256 is worked out here and must be the one in the .sha256 beside it. The result goes into the site with
`RELEASE=release.json preview.sh` (docs/DEPLOY_WEB.md), so the tagged code needs no change. The release day also becomes
the date of the devlog post about it.
"""
import argparse
import datetime
import hashlib
import json
import pathlib
import re
import sys
import urllib.error
import urllib.request

POST = "content/devlog/the-first-alpha.md"   # the post about this release: its title and date name the release day
REPO = "Khyretos/khymera-engine"
MONTHS = ("January February March April May June July August September October November December").split()
SUFFIX = {"windows": "windows-x86_64{}.zip", "linux": "linux-x86_64{}.tar.gz"}


def wanted(version):
    """(platform, kind, file name) of the four files a release needs."""
    return [(platform, kind, f"khymera-engine-{version}-" + suffix.format("" if kind == "main" else "-extras"))
            for platform, suffix in SUFFIX.items() for kind in ("main", "extras")]


def size_text(count):
    """1035358428 -> 1.04 GB, as file managers and browsers show it (thousands, not 1024)."""
    return f"{count / 1e9:.2f} GB" if count >= 1e9 else f"{count / 1e6:.0f} MB"


def from_folder(folder, name):
    """The size and SHA-256 of a file in the folder, checked against its .sha256."""
    path = folder / name
    if not path.is_file():
        raise SystemExit(f"release_files.py: {path} is missing")
    with path.open("rb") as file:
        digest = hashlib.file_digest(file, "sha256").hexdigest()
    beside = path.with_name(name + ".sha256")
    if not beside.is_file():
        raise SystemExit(f"release_files.py: {beside} is missing")
    said = beside.read_text().split()[0].lower()
    if said != digest:
        raise SystemExit(f"release_files.py: {name} is {digest}, its .sha256 says {said}")
    return path.stat().st_size, digest


def from_github(release, name):
    """The size and SHA-256 GitHub gives for a file of the release."""
    for asset in release["assets"]:
        if asset["name"] == name:
            kind, _, digest = (asset.get("digest") or "").partition(":")
            if kind != "sha256":
                raise SystemExit(f"release_files.py: GitHub gives no SHA-256 for {name}: use the folder with the files")
            return asset["size"], digest
    raise SystemExit(f"release_files.py: the release on GitHub has no {name}")


def put_in(site, release_file):
    """Puts the list in the site's data, and the release day in the title and date of the post about it."""
    text = release_file.read_text(encoding="utf-8")
    day = datetime.date.fromisoformat(json.loads(text)["date"])
    if day > datetime.datetime.now(datetime.timezone.utc).date():
        raise SystemExit(f"release_files.py: {day} is still to come, and Hugo leaves out a post of a later day")
    post = site / POST
    said, dates = re.subn(r"(?m)^date: .*$", f"date: {day}", post.read_text(encoding="utf-8"), count=1)
    said, titles = re.subn(r'(?m)^(title: ".* - )\d+ [A-Z][a-z]+(: )', rf"\g<1>{day.day} {MONTHS[day.month - 1]}\2", said, count=1)
    if (dates, titles) != (1, 1):
        raise SystemExit(f"release_files.py: no date or no days in the title of {post}")
    post.write_text(said, encoding="utf-8")
    (site / "data/release.json").write_text(text, encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("version", help="the tag, for example v0.1.0-alpha.1; with --into the file made earlier")
    parser.add_argument("dist", nargs="?", type=pathlib.Path, help="the folder with the files")
    parser.add_argument("--github", action="store_true", help="ask GitHub instead of reading a folder")
    parser.add_argument("--date", default=datetime.date.today().isoformat(), help="the release day (default: today)")
    parser.add_argument("--into", metavar="SITE", type=pathlib.Path, help="put the list in this copy of docs/website")
    args = parser.parse_args()
    if args.into:
        return put_in(args.into, pathlib.Path(args.version))
    if args.github == bool(args.dist):
        parser.error("give the folder or --github")
    datetime.date.fromisoformat(args.date)
    release = None
    if args.github:
        try:
            with urllib.request.urlopen(f"https://api.github.com/repos/{REPO}/releases/tags/{args.version}", timeout=30) as answer:
                release = json.load(answer)
        except urllib.error.HTTPError as error:
            raise SystemExit(f"release_files.py: GitHub shows no release {args.version} ({error.code})") from None
    files = []
    for platform, kind, name in wanted(args.version):
        count, digest = from_github(release, name) if release else from_folder(args.dist, name)
        files.append({"platform": platform, "kind": kind, "name": name, "size": size_text(count), "sha256": digest,
                      "url": f"https://github.com/{REPO}/releases/download/{args.version}/{name}"})
    json.dump({"version": args.version, "date": args.date, "files": files}, sys.stdout, indent=2)
    print()


if __name__ == "__main__":
    main()
