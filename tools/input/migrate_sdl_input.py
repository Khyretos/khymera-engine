#!/usr/bin/env python3
"""Rewrites SDL key, pad and mouse constants in games and demos to the engine's own names (task 158-20).

    python3 tools/input/migrate_sdl_input.py [--dry] [FILE...]

Only where the constant is handed to the engine's binding builders (InputModule::key / pad / padAxis / mouse,
usually `IM::key(SDL_SCANCODE_W)`) or to a game's own helper that forwards it: those take kke::Key,
kke::PadButton, kke::PadAxis and kke::MouseButton now (kke/InputKeys.h). SDL_Event handling is left alone:
that is kke::InputEvent's job. tools/input/sdl_names.json maps the names (made by gen_keys.py).
"""
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
NAMES = json.load(open(os.path.join(ROOT, "tools/input/sdl_names.json"), encoding="utf-8"))
CALL = re.compile(r"((?:kke::)?(?:IM|InputModule)::(?:key|pad|padAxis|mouse)\(\s*)(SDL_[A-Z0-9_]+)")


def rewrite(text):
    count = 0

    def sub(m):
        nonlocal count
        new = NAMES.get(m.group(2))
        if not new:
            return m.group(0)
        count += 1
        return m.group(1) + new

    return CALL.sub(sub, text), count


def main(argv):
    dry = "--dry" in argv
    files = [a for a in argv if not a.startswith("--")]
    if not files:
        for top in ("games", "demos"):
            for base, _, names in os.walk(os.path.join(ROOT, top)):
                files += [os.path.join(base, n) for n in names if n.endswith((".cpp", ".h"))]
    total = changed = 0
    for path in sorted(files):
        text = open(path, encoding="utf-8", errors="surrogateescape").read()
        new, n = rewrite(text)
        if n:
            total += n
            changed += 1
            if not dry:
                open(path, "w", encoding="utf-8", errors="surrogateescape").write(new)
    print("migrate_sdl_input: %d uses in %d files%s" % (total, changed, " (dry run)" if dry else ""))


if __name__ == "__main__":
    main(sys.argv[1:])
