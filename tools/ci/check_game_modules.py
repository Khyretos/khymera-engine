#!/usr/bin/env python3
"""Fails when a game's game.json does not list the modules its code adds.

    python3 tools/ci/check_game_modules.py          (from anywhere)
    python3 tools/ci/check_game_modules.py --fix    (rewrites the lists)

Every games/<game>/game.json has a "modules" list of module names (what
each module's name() returns). The check reads which modules the game's
own .cpp files add (addModule<...>) and compares: a name the game adds but
does not list, or lists but does not add, is an error. --fix keeps the
names that stay in their order, drops the extra ones and appends the
missing ones sorted. A game that adds a module must list it (BUG-076).
A Lua-only game (game.json "host") adds none itself: its host starts the
modules it lists, so there each listed name only has to be a real module.
"""

import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
GAMES = os.path.join(ROOT, "games")
# Games and feature demos live in two folders side by side (games/, demos/).
GAME_FOLDERS = [GAMES, os.path.join(ROOT, "demos")]


def game_dir(name):
    """The folder of game or demo `name` (games/<name> or demos/<name>)."""
    for top in GAME_FOLDERS:
        if os.path.isdir(os.path.join(top, name)):
            return os.path.join(top, name)
    return os.path.join(GAMES, name)


def game_names():
    """Every folder name in games/ and demos/, sorted."""
    return sorted(n for top in GAME_FOLDERS if os.path.isdir(top) for n in os.listdir(top))
CLASS = re.compile(
    # A module, or a module derived from another (task 179: dungeon::PartnerModule is a second
    # starter::PlayerModule).
    r"class\s+(\w+)\s*(?:final\s*)?:\s*public\s+(?:[\w]+::)*\w*Module\b(.*?)\n\};", re.S
)
NAME = re.compile(r'name\(\) const override \{ return "([^"]+)"')
ADD = re.compile(r"addModule<(?:[\w:]*::)?(\w+)>")


def module_names(tops):
    """Class name -> module name, for every Module under the given folders."""
    names = {}
    for top in tops:
        for folder, dirs, files in os.walk(top):
            dirs.sort()  # same order on every PC
            for f in sorted(files):
                if not f.endswith(".h"):
                    continue
                with open(os.path.join(folder, f), encoding="utf-8") as h:
                    text = h.read()
                for c in CLASS.finditer(text):
                    n = NAME.search(c.group(2))
                    if n:
                        names[c.group(1)] = n.group(1)
    return names


def added_modules(game_dir, names):
    """Module names the game's own .cpp files add."""
    added = set()
    # The project's root and its code folders (src/, animation/: the per-project layout, task 223c).
    for sub in ("", "src", "animation"):
        folder = os.path.join(game_dir, sub)
        if not os.path.isdir(folder):
            continue
        for f in sorted(os.listdir(folder)):
            if f.endswith(".cpp"):
                with open(os.path.join(folder, f), encoding="utf-8") as src:
                    for m in ADD.finditer(src.read()):
                        if m.group(1) in names:
                            added.add(names[m.group(1)])
    return added


def main():
    fix = "--fix" in sys.argv[1:]
    # Two games may each have a ShowcaseModule: a game's own classes win.
    everywhere = module_names([os.path.join(ROOT, "engine", "include")] + GAME_FOLDERS)
    checked, bad = 0, 0
    for game in sorted(game_names()):
        path = os.path.join(game_dir(game), "game.json")
        if not os.path.isfile(path):
            continue
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
        if "modules" not in data:
            continue
        checked += 1
        listed = data["modules"]
        if data.get("host"):
            # A Lua-only game runs in its host program, which starts the modules the list names
            # (task 158-40m: no Player in the list starts no character). Each name must be a real module.
            known = set(everywhere.values())
            unknown = [n for n in listed if n not in known]
            if unknown:
                bad += 1
                print(f"error: {os.path.relpath(path, ROOT)}: lists {', '.join(unknown)}, which no module is called")
            continue
        names = {**everywhere, **module_names([game_dir(game)])}
        added = added_modules(game_dir(game), names)
        missing = sorted(added - set(listed))
        extra = [n for n in listed if n not in added]
        if not missing and not extra:
            continue
        rel = os.path.relpath(path, ROOT)
        if fix:
            data["modules"] = [n for n in listed if n in added] + missing
            with open(path, "w", encoding="utf-8") as f:
                json.dump(data, f, indent=2, ensure_ascii=False)
                f.write("\n")
            print(f"fixed {rel}")
            continue
        bad += 1
        parts = []
        if missing:
            parts.append("modules list is missing " + ", ".join(missing))
        if extra:
            parts.append("lists " + ", ".join(extra) + " that the game does not add")
        print(f"error: {rel}: " + "; ".join(parts))
    if bad:
        return 1
    if not fix:
        print(f"ok: {checked} game.json files match")
    return 0


if __name__ == "__main__":
    sys.exit(main())
