#!/usr/bin/env python3
"""No rawget(_G, "<engine table>") in any Lua script of the tree (G689, Known mistakes #26).

    python3 tools/ci/check_lua_engine_rawget.py [ROOT]

A script's environment inherits the engine tables (console, physics, ...) through its
metatable, so rawget(_G, "console") skips them and is nil. Code behind `if console then`
then never runs and nothing says so: every kd_/cb_ console command went unregistered this
way (G660). Write the name itself. The script checker gives the same as K114 (docs/LUA_CHECK.md);
this scans every .lua file in the tree, also ones the checker is not run on (tests, tools).
third_party is left out (LuaCheck's own rawget(_G, "jit") is not a script).
"""

import json
import os
import re
import sys

# The repository; main() takes another from its own command line. Not read from sys.argv at import: under
# "python3 -m unittest discover -s ." the test imported this with argv[1] = "discover", which became the root
# (run_tools_unittests.sh, a06b61f67: test_the_repository_is_clean errored).
ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
CALL = re.compile(r"""\brawget\s*\(\s*(_G|_ENV)\s*,\s*(["'])([A-Za-z_][A-Za-z0-9_]*)\2\s*\)""")
SKIP_DIRS = {".git", "third_party", "node_modules", "build"}


def engine_tables():
    with open(os.path.join(ROOT, "engine", "api", "khy_lua_api.json"), encoding="utf-8") as f:
        return {t["name"] for t in json.load(f)["tables"]}


def problems(tables):
    out = []
    for d, dirs, names in os.walk(ROOT):
        dirs[:] = sorted(x for x in dirs if x not in SKIP_DIRS and not x.startswith("build-"))
        for n in sorted(names):
            if not n.endswith(".lua"):
                continue
            p = os.path.join(d, n)
            rel = os.path.relpath(p, ROOT).replace(os.sep, "/")
            try:
                with open(p, encoding="utf-8", errors="replace") as f:
                    for i, line in enumerate(f, 1):
                        code = line.split("--", 1)[0]
                        for m in CALL.finditer(code):
                            if m.group(3) in tables:
                                out.append(f"{rel}:{i}: rawget({m.group(1)}, \"{m.group(3)}\") is always nil in a "
                                           f"script (the engine tables come from the environment); write {m.group(3)}")
            except OSError:
                pass
    return out


def main():
    global ROOT
    if len(sys.argv) > 1:
        ROOT = os.path.abspath(sys.argv[1])
    found = problems(engine_tables())
    for p in found:
        print(p)
    if found:
        print(f"{len(found)} rawget of an engine table (K114, docs/LUA_CHECK.md)")
        return 1
    print("check_lua_engine_rawget: no rawget(_G, <engine table>) in the tree")
    return 0


if __name__ == "__main__":
    sys.exit(main())
