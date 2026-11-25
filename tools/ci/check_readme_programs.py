#!/usr/bin/env python3
"""README.md names every game and demo with the command that starts it (task 59).

    python3 tools/ci/check_readme_programs.py

Each folder of demos/ and games/ is a program (its name is GAME_NAME in its CMakeLists.txt, or the
folder's name). The README must show `./kke demo NAME` (a demo, "_demo" left out) or `./kke game NAME`
for it. A few folders are not started that way and are named another way (EXCEPTIONS): the README
must still say the folder's name. A folder that is added and not named in the README fails here, so
the list a newcomer reads cannot fall behind the code.
"""

import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

# folder -> text the README must contain. These are not `./kke game NAME` programs:
EXCEPTIONS = {
    "demos/two_d_demo": "two_d_demo",      # Lua only: starter_game runs it
    "games/template": "games/template",    # copied by tools/new_game
    "games/first_lua_game": "first_lua_game",  # runs inside kke_demo
    "games/command_kit": "games/command_kit",  # a library
    "games/scribble_dungeon": "./kke editor scribble_dungeon",  # a project folder opened in the editor
}


def program_name(folder):
    path = os.path.join(ROOT, folder, "CMakeLists.txt")
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            text = f.read()
        m = re.search(r"set\(GAME_NAME\s+(\w+)\)", text) or re.search(r"kke_add_game\((\w+)", text)
        if m:
            return m.group(1)
    return os.path.basename(folder)


def folders():
    for kind in ("demos", "games"):
        base = os.path.join(ROOT, kind)
        for name in sorted(os.listdir(base)):
            if os.path.isdir(os.path.join(base, name)):
                yield f"{kind}/{name}"


def expected(folder):
    if folder in EXCEPTIONS:
        return EXCEPTIONS[folder]
    name = program_name(folder)
    if folder.startswith("demos/"):
        return f"./kke demo {name[:-5] if name.endswith('_demo') else name}"
    if name == "kke_demo":
        return "./kke game kke_demo"
    return f"./kke game {name}"


def problems(readme=None):
    if readme is None:
        with open(os.path.join(ROOT, "README.md"), encoding="utf-8") as f:
            readme = f.read()
    out = []
    for folder in folders():
        want = expected(folder)
        # the command must end at a space, a backtick, punctuation or the line end, so "./kke demo cloth" is not matched by "./kke demo cloth_x"
        if not re.search(re.escape(want) + r"(?=[\s`|\])/.,;:]|$)", readme):
            out.append(f"README.md does not show how to start {folder}: it should contain '{want}'")
    return out


def main():
    found = problems()
    for p in found:
        print(p)
    count = len(list(folders()))
    print(f"check_readme_programs: {'FAIL' if found else 'OK'} ({count} folders)")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
