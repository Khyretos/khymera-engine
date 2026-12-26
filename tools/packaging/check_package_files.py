#!/usr/bin/env python3
"""Does a download hold every data file of its games and demos, where the programs look?

    python3 tools/packaging/check_package_files.py PACKAGE [PACKAGE ...]

PACKAGE is an unpacked download or its archive (.tar.gz, .zip); give the main one and its extras together. Every file of games/ and demos/
in git that is not code, a page, a test or a picture for a page has to be in the package, byte for byte:
  - under runtime/ when the game is a program of its own (it has a CMakeLists.txt that makes one),
  - in install/ when it is a project of scripts, which the editor opens.
Names every file that is not there and fails. On 23 Dec 2026 seven levels, a font and two day-and-night scripts were in
install/ only: the games started without them and said nothing.

Also fails on paths Windows' own unzip stops at: two names that differ only in capitals (the manual's index.html and
Index.html did), names Windows can't make, and very long ones.
"""
import hashlib
import re
import subprocess
import sys
import tarfile
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
# Not data a running game reads: code, pages, build files, tools.
NOT_DATA = (".cpp", ".h", ".hpp", ".c", ".md", ".txt", ".cmake", ".py", ".sh", ".gitignore", ".gitattributes")
NOT_DATA_FOLDERS = {"docs", "tests", "src", ".khy"}
# path: why the package may come without it
LEFT_OUT = {
    "demos/crowd_demo/rules/town_rules.json": "the rules built into the program, written out as an example",
    "games/kreative_destruction/card_min_size": "read by the build (which impostor cards to bake)",
    "games/command_kit/game.json": "a library the command games share, not a game",
    "games/cookbook/game.json": "the cookbook starts without its manifest, on the engine's defaults",
}

# A path inside the download: "Extract all" puts it in Downloads\NAME\NAME\, and Windows stops at 260 characters in all.
LONGEST = 125
# Devices, whatever follows the dot, characters no file name may hold, and a dot or space at the end.
BAD_NAME = re.compile(r'^(con|prn|aux|nul|com[0-9]|lpt[0-9])(\.|$)|[<>:"|?*\\\x00-\x1f]|[. ]$', re.IGNORECASE)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def data_files(root):
    """The games' and demos' files a running game may read, as paths relative to root."""
    out = subprocess.run(["git", "-c", "safe.directory=*", "-C", str(root), "ls-files", "-z", "games", "demos"], capture_output=True, check=True).stdout
    for rel in filter(None, out.decode().split("\0")):
        parts = rel.split("/")
        if len(parts) < 3 or rel.endswith(NOT_DATA) or NOT_DATA_FOLDERS & set(parts[2:-1]):
            continue
        if (root / rel).is_file():
            yield rel


def is_program(root, game):
    """True when games/<x> or demos/<x> has a CMakeLists.txt that makes a program."""
    lists = root / game / "CMakeLists.txt"
    return lists.is_file() and re.search(r"^\s*khy_add_\w+\(", lists.read_text(encoding="utf-8"), re.MULTILINE) is not None


def packed(package):
    """(path inside the download, bytes) of every file of an unpacked download or an archive of one."""
    package = Path(package)
    if package.is_dir():
        for p in package.rglob("*"):
            if p.is_file():
                yield p.relative_to(package).as_posix(), p.read_bytes()
    elif zipfile.is_zipfile(package):
        with zipfile.ZipFile(package) as z:
            for info in z.infolist():
                if not info.is_dir():
                    yield info.filename.split("/", 1)[-1], z.read(info)
    else:
        with tarfile.open(package) as t:
            for info in t:
                if info.isfile():
                    yield info.name.removeprefix("./").split("/", 1)[-1], t.extractfile(info).read()


def missing(packages, root=ROOT, left_out=None):
    """(file in the repository, where the package should hold it) for every one that is not there."""
    left_out = LEFT_OUT if left_out is None else left_out
    held = {"runtime": set(), "install": set()}
    for package in packages:
        for rel, data in packed(package):
            top = rel.split("/", 1)[0]
            if top in held:
                held[top].add(digest(data))
    gone = []
    for rel in data_files(root):
        where = "runtime" if is_program(root, "/".join(rel.split("/")[:2])) else "install"
        if rel not in left_out and digest((root / rel).read_bytes()) not in held[where]:
            gone.append((rel, where + "/"))
    return gone


def windows_trouble(names):
    """What Windows' own unzip can't make of these paths inside a download, one line each."""
    seen, out = {}, []
    for rel in sorted(set(names)):
        first = seen.setdefault(rel.lower(), rel)
        if first != rel:
            out.append(f"{first} and {rel} are the same file on Windows")
        if len(rel) > LONGEST:
            out.append(f"{rel} is {len(rel)} characters long, more than {LONGEST}")
        if any(BAD_NAME.search(part) for part in rel.split("/")):
            out.append(f"{rel} is a name Windows can't make")
    return out


def main(argv):
    if len(argv) < 2:
        print(__doc__.split("\n\n")[1].strip(), file=sys.stderr)
        return 2
    gone = missing(argv[1:])
    for rel, where in gone:
        print(f"check_package_files: {rel} is not in the download's {where}", file=sys.stderr)
    trouble = windows_trouble(rel for package in argv[1:] for rel, _ in packed(package))
    for line in trouble:
        print(f"check_package_files: {line}", file=sys.stderr)
    return 1 if gone or trouble else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
