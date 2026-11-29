#!/usr/bin/env python3
"""Finds SDL_Event objects that are only partly zeroed.

    python3 tools/ci/check_sdl_events.py          exit 1 on any
    python3 tools/ci/check_sdl_events.py FILE...  only these files

SDL_Event is a union. `SDL_Event e{}` (or `= {}`, or `SDL_Event{}`) only
initializes the union's first member, `type`; the other bytes keep whatever
was in that memory. GCC happens to zero them all, clang doesn't. A key event
made that way carries a random `which` (keyboard id), and khy::InputDevices
then files the key under a keyboard that doesn't exist: a played input tape
lost its first key release on every clang build and the key stayed held.

Write `SDL_Event e; SDL_zero(e);` instead (SDL's memset), or give a struct
holding one a constructor that does (khy::TapeEvent). An event SDL_PollEvent
fills needs neither.

It is a text scan, not a compiler. Comments are skipped.
"""

import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCAN = ["engine", "games", "demos", "tools", "tests", "samples"]
SKIP_DIRS = {"build", "_deps", "external", "third_party", ".git"}
EXTS = (".cpp", ".h", ".hpp", ".cc", ".mm")

PARTLY = re.compile(r"\bSDL_Event\s*(\w+\s*)?(=\s*)?\{\s*\}")
COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.S)


def check_file(path, rel):
    try:
        with open(path, encoding="utf-8") as f:
            text = f.read()
    except (OSError, UnicodeDecodeError):
        return []
    # Comments blanked, newlines kept, so line numbers still match.
    text = COMMENT.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), text)
    problems = []
    for m in PARTLY.finditer(text):
        line = text.count("\n", 0, m.start()) + 1
        problems.append(f"{rel}:{line}: '{m.group(0)}' zeroes only the event's type; "
                        f"write 'SDL_Event e; SDL_zero(e);'")
    return problems


def files_to_scan(args):
    if args:
        for a in args:
            yield os.path.abspath(a)
        return
    for top in SCAN:
        for dirpath, dirnames, filenames in os.walk(os.path.join(ROOT, top)):
            dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIRS and not (d.startswith("build") and d != "build-setup"))
            for name in sorted(filenames):
                if name.endswith(EXTS):
                    yield os.path.join(dirpath, name)


def main(argv):
    problems = []
    count = 0
    for path in files_to_scan(argv[1:]):
        count += 1
        problems += check_file(path, os.path.relpath(path, ROOT))
    for p in problems:
        print(p)
    if problems:
        print(f"\n{len(problems)} partly zeroed SDL_Event(s) in {count} files.")
        return 1
    print(f"Every SDL_Event made in {count} files is zeroed whole.")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
