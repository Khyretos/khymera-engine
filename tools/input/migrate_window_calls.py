#!/usr/bin/env python3
"""Rewrites the SDL window calls games make into khy::Window's own (task 225).

    python3 tools/input/migrate_window_calls.py [--dry]

    SDL_SetWindowRelativeMouseMode(X.window().handle(), v)  ->  X.window().setMouseCaptured(v)
    SDL_GetWindowSize(X.window().handle(), &w, &h);         ->  X.window().size(w, h);
    SDL_Event quit; SDL_zero(quit); quit.type = SDL_EVENT_QUIT; SDL_PushEvent(&quit);  ->  m_app->window().requestClose();

Calls used as a condition (`if (!SDL_GetWindowSize(...))`) are left for a hand edit.
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
CAPTURE = re.compile(r"SDL_SetWindowRelativeMouseMode\(\s*([\w\.\(\)]+?)(\.|->)window\(\)\.handle\(\),\s*([^;]+?)\);")
SIZE = re.compile(r"(?<![!(\w])SDL_GetWindowSize\(\s*([\w\.\(\)]+?)(\.|->)window\(\)\.handle\(\),\s*&(\w+),\s*&(\w+)\);")
QUIT = re.compile(r"SDL_Event (\w+);\s*SDL_zero\(\1\);\s*\1\.type = SDL_EVENT_QUIT;\s*SDL_PushEvent\(&\1\);")


def rewrite(text):
    n = 0

    def cap(m):
        nonlocal n
        n += 1
        return "%s%swindow().setMouseCaptured(%s);" % (m.group(1), m.group(2), m.group(3))

    def size(m):
        nonlocal n
        n += 1
        return "%s%swindow().size(%s, %s);" % (m.group(1), m.group(2), m.group(3), m.group(4))

    def quit_(m):
        nonlocal n
        if "m_app->" not in text:
            return m.group(0)
        n += 1
        return "m_app->window().requestClose();"

    text = CAPTURE.sub(cap, text)
    text = SIZE.sub(size, text)
    text = QUIT.sub(quit_, text)
    return text, n


def main(argv):
    dry = "--dry" in argv
    total = changed = 0
    for top in ("games", "demos"):
        for base, _, names in os.walk(os.path.join(ROOT, top)):
            for name in names:
                if not name.endswith((".cpp", ".h")):
                    continue
                path = os.path.join(base, name)
                text = open(path, encoding="utf-8", errors="surrogateescape").read()
                new, n = rewrite(text)
                if n:
                    total += n
                    changed += 1
                    if not dry:
                        open(path, "w", encoding="utf-8", errors="surrogateescape").write(new)
    print("migrate_window_calls: %d calls in %d files%s" % (total, changed, " (dry run)" if dry else ""))


if __name__ == "__main__":
    main(sys.argv[1:])
