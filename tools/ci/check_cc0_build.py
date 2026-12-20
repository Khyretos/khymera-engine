#!/usr/bin/env python3
"""A CC0-only build holds no paid or licensed asset (task 58).

    python3 tools/ci/check_cc0_build.py              # the repository: nothing licensed is tracked by git
    python3 tools/ci/check_cc0_build.py build-cc0    # and the build folder (and any export folder after it)

The free download is built with `cmake --preset cc0` (KHY_ASSETS=cc0): licensed and non-free packs (Synty,
Unity Asset Store, Mixamo, your own sprite and sound packs) are never looked for. This is the net under that:

  1. no file under assets/synty, assets/unity-store, assets/sprites, assets/sounds, assets/animations/mixamo or
     assets/animations/synty is tracked by git (their READMEs excepted), and no project's copies of a pack
     (games/*/assets, demos/*/assets) except the READMEs, MANIFEST.md, IGNORE.txt, RUNTIME_OK.txt, MISSING_OK.txt and
     EXTRA.txt that explain them;
  2. a build folder was configured with KHY_ASSETS=cc0 and compiled with KHY_CC0_ONLY;
  3. no file inside a build or export folder sits in a licensed pack folder (those names, or a cooked-art file).
"""

import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PAID_FOLDERS = ("assets/synty/", "assets/unity-store/", "assets/sprites/", "assets/sounds/",
                "assets/animations/mixamo/", "assets/animations/synty/")
# RUNTIME_OK.txt: check_bake_complete's list of run-time asset names left unbaked on purpose (G816b, KD), text like IGNORE.txt.
# MISSING_OK.txt: check_bake_complete's list of names a game makes itself at run time (tennis lightmaps/tennis-park.png), text too.
# EXTRA.txt: gather_assets' and check_bake_complete's list of names or globs a project builds at run time (G121; crowd_demo's
# catalog-scanned SK_Character_* people), text like IGNORE.txt: only names, never a pack's file.
ALLOWED_NAMES = {"README.md", "MANIFEST.md", "IGNORE.txt", "RUNTIME_OK.txt", "MISSING_OK.txt", "EXTRA.txt"}
PAID_PART = re.compile(r"(^|/)(synty|unity-store|mixamo)(/|$)|(^|/)assets/(sprites|sounds)/|(^|/)cooked-art/|\.khy-art\.key$", re.I)
# Our own stand-ins that sit where a copy of a pack would (written by us, not taken from a pack).
OWN_STAND_INS = {"demos/dungeon_demo/assets/models/torch.obj"}
PROJECT_COPY = re.compile(r"^(games|demos)/[^/]+/assets/(.+)$")


def tracked_problems(files):
    out = []
    for f in files:
        name = os.path.basename(f)
        if f.startswith(PAID_FOLDERS) and name not in ALLOWED_NAMES:
            out.append(f"{f}: a licensed pack file is tracked by git (assets/ paid folders are ignored on purpose)")
            continue
        m = PROJECT_COPY.match(f)
        if m and name not in ALLOWED_NAMES and f not in OWN_STAND_INS:
            out.append(f"{f}: a copy of a pack inside a project is tracked by git (only README.md, MANIFEST.md, IGNORE.txt, RUNTIME_OK.txt, MISSING_OK.txt, EXTRA.txt belong there)")
    return out


def tracked_files(root=ROOT):
    try:
        res = subprocess.run(["git", "-C", root, "ls-files"], capture_output=True, text=True, check=True)
    except (OSError, subprocess.CalledProcessError):
        return None
    return res.stdout.splitlines()


def build_problems(build):
    out = []
    cache = os.path.join(build, "CMakeCache.txt")
    if not os.path.exists(cache):
        return [f"{build}: no CMakeCache.txt: not a configured build folder"]
    with open(cache, encoding="utf-8", errors="replace") as f:
        text = f.read()
    m = re.search(r"^KHY_ASSETS:[A-Z]+=(\S*)", text, re.M)
    if not m or m.group(1) != "cc0":
        out.append(f"{build}: configured with KHY_ASSETS={m.group(1) if m else '(unset)'}, not cc0 (use `cmake --preset cc0`)")
    ninja = os.path.join(build, "build.ninja")
    if os.path.exists(ninja):
        with open(ninja, encoding="utf-8", errors="replace") as f:
            if "KHY_CC0_ONLY=1" not in f.read():
                out.append(f"{build}: compiled without KHY_CC0_ONLY=1")
    for dirpath, dirs, names in os.walk(build):
        rel_dir = os.path.relpath(dirpath, build).replace(os.sep, "/")
        dirs[:] = [d for d in dirs if d not in ("CMakeFiles", "_deps", ".ninja_deps")]
        for n in names:
            rel = n if rel_dir == "." else f"{rel_dir}/{n}"
            if PAID_PART.search(rel) and n not in ALLOWED_NAMES:
                out.append(f"{build}/{rel}: a licensed pack file inside a CC0-only build")
    return out


def folder_problems(folder):
    out = []
    for dirpath, _dirs, names in os.walk(folder):
        for n in names:
            rel = os.path.relpath(os.path.join(dirpath, n), folder).replace(os.sep, "/")
            if PAID_PART.search(rel) and n not in ALLOWED_NAMES:
                out.append(f"{folder}/{rel}: a licensed pack file in a CC0-only download")
    return out


def main(argv):
    problems = []
    files = tracked_files()
    if files is not None:
        problems += tracked_problems(files)
    if argv:
        problems += build_problems(argv[0])
        for extra in argv[1:]:
            problems += folder_problems(extra)
    for p in problems:
        print(p)
    print(f"check_cc0_build: {'FAIL' if problems else 'OK'}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
