#!/usr/bin/env python3
"""Fails when a developer tool is inside a game that will ship (G357).

A shipping build (-DKHY_SHIPPING=ON, docs/ANTI_CHEAT.md) compiles the developer tools out; this looks inside the built
program for each tool's own text and exits 1 naming any it finds, so a release can't go out with the console, the live
link (the socket agents and tests drive a run through) or the hitch log in it.

    python3 tools/ci/check_no_dev_tools.py build-ship/bin/games/starter_game [more programs or folders]

A folder is searched for programs and shared libraries (.so, .dll, .dylib, .exe, files with the executable bit).
"""
from __future__ import annotations

import os
import pathlib
import sys

# Text only the tool's own code holds: present in the program exactly when that code was linked in.
MARKERS = {
    "developer console (khy/DevConsole.h)": [b"Type help for the list."],
    "developer console window (DevConsoleModule)": [b"Developer console. help lists the commands"],
    "Lua console commands (console.command)": [b"console.command: a name without spaces"],
    "hitch log (khy/HitchLog.h)": [b"hitches on: frames over"],
    "live link (LiveLinkModule, KHY_LIVE)": [b"no key called '"],
}


def programs(path: pathlib.Path):
    if path.is_file():
        yield path
        return
    for p in sorted(path.rglob("*")):
        if not p.is_file() or p.is_symlink():
            continue
        if p.suffix in (".so", ".dll", ".dylib", ".exe") or (p.suffix == "" and os.access(p, os.X_OK)):
            yield p


def found_in(data: bytes) -> list[str]:
    return [tool for tool, texts in MARKERS.items() if any(t in data for t in texts)]


def main(argv: list[str]) -> int:
    if not argv:
        print(__doc__.strip())
        return 2
    bad = 0
    checked = 0
    for arg in argv:
        root = pathlib.Path(arg)
        if not root.exists():
            print(f"check_no_dev_tools: {arg} does not exist")
            return 2
        for p in programs(root):
            checked += 1
            tools = found_in(p.read_bytes())
            if tools:
                bad += 1
                print(f"DEV TOOLS SHIP in {p}: " + "; ".join(tools))
    if checked == 0:
        print("check_no_dev_tools: no programs found")
        return 2
    if bad:
        print(f"check_no_dev_tools: {bad} of {checked} program(s) hold developer tools: build them with -DKHY_SHIPPING=ON (docs/ANTI_CHEAT.md)")
        return 1
    print(f"check_no_dev_tools: {checked} program(s), no developer tools inside")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
