#!/usr/bin/env python3
"""Every game and demo says how to start it: in README.md, and at the top of its own README (tasks 59 and 34).

    python3 tools/ci/check_readme_programs.py

Each folder of demos/ and games/ is a program (its name is GAME_NAME in its CMakeLists.txt, or the
folder's name). The README must show `./khy demo NAME` (a demo, "_demo" left out) or `./khy game NAME`
for it. A few folders are not started that way and are named another way (EXCEPTIONS): the README
must still say the folder's name. A folder that is added and not named in the README fails here, so
the list a newcomer reads cannot fall behind the code.

The folder's own README.md must start with the command too (row 34): before its second "## " heading
(so in the intro or the first section, "## Run it") it shows `./khy demo NAME` / `./khy game NAME` or
the program itself (`./demos/NAME`, `./games/NAME`, `build/bin/games/NAME`). A README that says where
the art packs go (`assets/synty`, `KHY_ASSETS_DIR`, `KHY_SYNTY_DIR`) says it there as well, next to the
command, so nobody starts a game that needs packs without knowing where they are looked for.
"""

import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

# folder -> text the README must contain. These are not `./khy game NAME` programs:
EXCEPTIONS = {
    "demos/two_d_demo": "two_d_demo",      # Lua only: starter_game runs it
    "games/template": "games/template",    # copied by tools/new_game
    "games/first_lua_game": "first_lua_game",  # runs inside khy_demo
    "games/command_kit": "games/command_kit",  # a library
    "games/scribble_dungeon": "./khy editor scribble_dungeon",  # a project folder opened in the editor
}

# folder -> the command its own README starts with, when that is not the folder's own program (None: no program at all).
OWN_RUN = {
    "demos/two_d_demo": "./games/starter_game",       # KHY_SCRIPTS_DIR=<this folder's scripts> ./games/starter_game
    "games/first_lua_game": "./games/khy_demo",       # its scripts are copied into khy_demo
    "games/scribble_dungeon": "./games/starter_game",  # KHY_SCRIPTS_DIR=<this folder's scripts> ./games/starter_game
    "games/command_kit": None,                         # a library the command games link
}

ART_DIRS = re.compile(r"assets/synty|KHY_ASSETS_DIR|KHY_SYNTY_DIR")
# a command ends at a space, a backtick, punctuation or the line end, so "./khy demo cloth" is not matched by "./khy demo cloth_x"
END = r"(?=[\s`|\])/.,;:]|$)"


def program_name(folder):
    path = os.path.join(ROOT, folder, "CMakeLists.txt")
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            text = f.read()
        m = re.search(r"set\(GAME_NAME\s+(\w+)\)", text) or re.search(r"khy_add_game\((\w+)", text)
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
        return f"./khy demo {name[:-5] if name.endswith('_demo') else name}"
    if name == "khy_demo":
        return "./khy game khy_demo"
    return f"./khy game {name}"


def problems(readme=None):
    if readme is None:
        with open(os.path.join(ROOT, "README.md"), encoding="utf-8") as f:
            readme = f.read()
    out = []
    for folder in folders():
        want = expected(folder)
        if not re.search(re.escape(want) + END, readme):
            out.append(f"README.md does not show how to start {folder}: it should contain '{want}'")
    return out


def top_of(text):
    """The README up to its second "## " heading (headings inside ``` blocks don't count)."""
    lines, seen, fenced = [], 0, False
    for line in text.splitlines():
        if line.startswith("```"):
            fenced = not fenced
        elif not fenced and line.startswith("## "):
            seen += 1
            if seen == 2:
                break
        lines.append(line)
    return "\n".join(lines)


def run_commands(folder):
    """The commands that start this folder's program, any one of which the top of its README must show."""
    if folder in OWN_RUN:
        return [] if OWN_RUN[folder] is None else [OWN_RUN[folder]]
    name = program_name(folder)
    kind = folder.split("/")[0]
    return [expected(folder), f"./{kind}/{name}", f"bin/{kind}/{name}"]


def own_problems(folder, text=None):
    """What the folder's own README.md lacks at its top: the command that starts it, and where its art packs go."""
    if folder in OWN_RUN and OWN_RUN[folder] is None:
        return []
    if text is None:
        path = os.path.join(ROOT, folder, "README.md")
        if not os.path.exists(path):
            return [f"{folder} has no README.md: it should start with the command that runs it"]
        with open(path, encoding="utf-8") as f:
            text = f.read()
    top = top_of(text)
    out = []
    wants = run_commands(folder)
    if not any(re.search(re.escape(w) + END, top) for w in wants):
        out.append(f"{folder}/README.md does not start with the command that runs it: before its second '## ' heading it should show '{wants[0]}'")
    if ART_DIRS.search(text) and not ART_DIRS.search(top):
        out.append(f"{folder}/README.md says where the art packs go only further down: say it next to the run command too (assets/synty or KHY_ASSETS_DIR)")
    return out


def main():
    found = problems()
    for folder in folders():
        found += own_problems(folder)
    for p in found:
        print(p)
    count = len(list(folders()))
    print(f"check_readme_programs: {'FAIL' if found else 'OK'} ({count} folders, README.md and each folder's own)")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
