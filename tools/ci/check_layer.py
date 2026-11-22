#!/usr/bin/env python3
"""The engine layer check (task 158-20): games and demos use the engine's own API, not its libraries.

    python3 tools/ci/check_layer.py            exit 1 on a new direct use, or an allowlist entry no longer needed
    python3 tools/ci/check_layer.py --update   rewrite tools/ci/layer_allowlist.json to today's state
    python3 tools/ci/check_layer.py --report   counts per library and the worst files

Kees: "with any update for every library I don't need to redo my game because some names changed".
A game or demo may not `#include` a third-party header (Jolt, SDL, RmlUi, ImGui, Vulkan, ENet, miniaudio,
Box2D) unless tools/ci/layer_allowlist.json lists that file for that library. The list is today's state,
so it can only shrink: a file that no longer needs an entry must have it removed (run --update), and a new
file may not add one. The same goes for the engine's public headers (engine/include): the ones that pull
a library into every game that includes them are listed too, and the cleanup removes them one by one.
glm is the engine's math vocabulary and is not checked.

It is a text scan of #include lines, comments and strings aside.
"""

import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ALLOW = os.path.join(ROOT, "tools", "ci", "layer_allowlist.json")
SCAN = ["games", "demos", os.path.join("engine", "include")]
EXTS = (".cpp", ".h", ".hpp", ".cc", ".mm")
SKIP_DIRS = {"build", "_deps", "third_party", ".git"}
LIBS = {
    "jolt": re.compile(r"^(JPH|Jolt)/"),
    "sdl": re.compile(r"^SDL3?/|^SDL\.h$|^SDL_"),
    "rmlui": re.compile(r"^RmlUi/"),
    "imgui": re.compile(r"^imgui|^ImGuizmo"),
    "vulkan": re.compile(r"^vulkan/|^volk\.h$|^vk_mem_alloc"),
    "enet": re.compile(r"^enet/"),
    "miniaudio": re.compile(r"^miniaudio"),
    "box2d": re.compile(r"^box2d/"),
}
# Libraries that sit behind ONE backend: inside the engine only these files (or folders) may include them, so
# swapping the library means replacing exactly these (docs/BACKENDS.md). SDL, RmlUi and ImGui are still spread over
# many engine modules (listed in the docs as not yet swappable), so they are not pinned here.
BACKEND_HOMES = {
    "jolt": ["engine/src/backends/physics/jolt/"],
    "miniaudio": ["engine/src/backends/audio/"],
    "box2d": ["engine/src/RigidWorld2D.cpp"],
    "enet": ["engine/src/net/EnetTransport.cpp", "engine/src/server/DirectoryNet.cpp"],
}
INCLUDE = re.compile(r'^\s*#\s*include\s*[<"]([^>"]+)[>"]')
# Pins (task 221): a library that lives wholly in its backend folder. No other file in the engine, its
# tests, games or tools may include it, and no allowlist entry can excuse one (docs/BACKENDS.md).
PINS = {
    "imgui": ["engine/src/backends/imgui/"],
}
PIN_SCAN = ["engine", "games", "demos", "tests", "tools"]


def scan():
    """{relative path: sorted libraries it includes directly}"""
    found = {}
    for top in SCAN:
        for base, dirs, files in os.walk(os.path.join(ROOT, top)):
            dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
            for name in files:
                if not name.endswith(EXTS):
                    continue
                path = os.path.join(base, name)
                libs = set()
                with open(path, encoding="utf-8", errors="replace") as f:
                    for line in f:
                        m = INCLUDE.match(line)
                        if not m:
                            continue
                        for lib, pat in LIBS.items():
                            if pat.search(m.group(1)):
                                libs.add(lib)
                if libs:
                    found[os.path.relpath(path, ROOT).replace(os.sep, "/")] = sorted(libs)
    return found


def outside_homes():
    """Engine source files that include a backend-pinned library from outside its home."""
    bad = []
    for base, dirs, files in os.walk(os.path.join(ROOT, "engine", "src")):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
        for name in files:
            if not name.endswith(EXTS):
                continue
            path = os.path.join(base, name)
            rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
            with open(path, encoding="utf-8", errors="replace") as f:
                for line in f:
                    m = INCLUDE.match(line)
                    if not m:
                        continue
                    for lib, homes in BACKEND_HOMES.items():
                        if LIBS[lib].search(m.group(1)) and not any(rel.startswith(h) for h in homes):
                            bad.append("%s includes %s outside its backend (%s): keep the library in its backend files" % (rel, lib, ", ".join(homes)))
    return bad


def pinned():
    """Lines naming each file that includes a pinned library outside its backend folder."""
    out = []
    for base_dir in PIN_SCAN:
        for base, dirs, files in os.walk(os.path.join(ROOT, base_dir)):
            dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
            for name in files:
                if not name.endswith(EXTS):
                    continue
                path = os.path.join(base, name)
                rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
                with open(path, encoding="utf-8", errors="replace") as f:
                    for line in f:
                        m = INCLUDE.match(line)
                        if not m:
                            continue
                        for lib, homes in PINS.items():
                            if LIBS[lib].search(m.group(1)) and not any(rel.startswith(h) for h in homes):
                                out.append("%s includes %s: only %s may (use kke/Gui.h)" % (rel, m.group(1), " or ".join(homes)))
    return sorted(set(out))


def load():
    try:
        with open(ALLOW, encoding="utf-8") as f:
            return json.load(f).get("files", {})
    except FileNotFoundError:
        return {}


def main(argv):
    now = scan()
    if "--update" in argv:
        with open(ALLOW, "w", encoding="utf-8") as f:
            json.dump({"about": "Files that include a third-party header directly (tools/ci/check_layer.py). Only shrinks: --update after removing one.",
                       "files": dict(sorted(now.items()))}, f, indent=1)
            f.write("\n")
        print("check_layer: wrote %d files" % len(now))
        return 0
    if "--report" in argv:
        per = {}
        for path, libs in now.items():
            part = "public headers" if path.startswith("engine/include") else "games and demos"
            for lib in libs:
                per.setdefault((part, lib), []).append(path)
        for (part, lib), files in sorted(per.items()):
            print("%-16s %-10s %3d files" % (part, lib, len(files)))
        return 0
    allowed = load()
    bad = []
    for path, libs in sorted(now.items()):
        extra = [lib for lib in libs if lib not in allowed.get(path, [])]
        if extra:
            bad.append("%s includes %s directly: use the engine's API (kke/...) instead, or add the missing engine call" % (path, ", ".join(extra)))
    stale = []
    for path, libs in sorted(allowed.items()):
        gone = [lib for lib in libs if lib not in now.get(path, [])]
        if gone:
            stale.append("%s no longer includes %s: run tools/ci/check_layer.py --update so the list shrinks" % (path, ", ".join(gone)))
    bad += outside_homes()
    pins = pinned()
    for line in bad + stale + pins:
        print("check_layer: " + line)
    if bad or stale or pins:
        return 1
    print("check_layer: OK, %d files with a direct library include (the allowlist only shrinks)" % len(now))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
