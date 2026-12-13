#!/usr/bin/env python3
"""Every generated file in the tree is what its generator makes now (G695, Known mistakes #27).

    python3 tools/ci/check_generated.py          # the gate: fails on any drift, names the file and the command
    python3 tools/ci/check_generated.py --fix    # regenerates them all (runs anywhere: cloud, PC, CI; no build needed)

Threads hand-edited engine/api/khy_lua_api.json (spliced their own table in) instead of regenerating it, and the
file drifted from the bindings and docs it is made from: its source lines, counts and examples went stale on the
head itself. Each generator below compares what it would write with the file in the tree (its --check mode, made
in memory, nothing written); this runs them all, so one gate catches a hand edit or a forgotten regenerate.
Never edit these files by hand: change the source (C++ bindings, docs/api/lua/*.yaml, docs/SCRIPTING.md, panel
code) and run --fix. BUILD runs this on intake, before the build; a patch that fails it goes back to its thread.
"""

import os
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))

# (what it makes, the generator, its check arguments, its regenerate arguments)
GENERATORS = [
    ("engine/api/khy_lua_api.json + engine/api/lua/*.lua", "tools/api_index/lua_index.py", ["--check"], []),
    ("engine/api/khy_examples.json", "tools/api_index/examples_index.py", ["--check"], []),
    ("engine/src/CodeCppApi.cpp", "tools/editor/gen_cpp_api.py", ["--check"], []),
    ("engine/src/CodeApiNames.cpp", "tools/editor/gen_lua_api.py", ["--check"], []),
    ("engine/src/modules/EditorSearchIndex.inc", "tools/editor/gen_search_index.py", ["--check"], []),
    ("engine/src/EditorIconNames.cpp", "tools/editor/gen_icon_names.py", ["--check"], []),
]


def run(script, args):
    p = subprocess.run([sys.executable, os.path.join(ROOT, script)] + args, cwd=ROOT, capture_output=True, text=True)
    lines = [l for l in (p.stdout + p.stderr).splitlines() if l.strip() and "up to date" not in l and not l.startswith("note:")]
    return p.returncode, lines


def main():
    fix = "--fix" in sys.argv[1:]
    bad = 0
    for made, script, check, regen in GENERATORS:
        if fix:
            rc, lines = run(script, regen)
            print(f"{'remade' if rc == 0 else 'FAILED'}: {made} ({script})")
            if rc:
                bad += 1
                for l in lines[-5:]:
                    print("   ", l)
            continue
        rc, lines = run(script, check)
        if rc == 0:
            print(f"ok: {made}")
        else:
            bad += 1
            print(f"DRIFT: {made} is not what {script} makes: run python3 tools/ci/check_generated.py --fix (never edit it by hand)")
            for l in lines[-5:]:
                print("   ", l)
    if fix:
        if bad == 0:
            print("all generated files remade: check them in with your change")
        return 1 if bad else 0
    print(f"check_generated: {len(GENERATORS) - bad} of {len(GENERATORS)} generated files up to date")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
