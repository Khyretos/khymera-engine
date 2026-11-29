#!/usr/bin/env python3
"""Fails when std::to_string is called with a float or double (task 119).

C++26 changes what std::to_string(float) writes ("2" instead of "2.000000"),
so text that must stay the same (keys, labels, scripts, CSS values) is made
with khy::floatText (khy/Text.h) instead.

The check compiles (syntax only) every file that mentions to_string, with a
header that turns std::to_string(x) into a call that refuses a floating x.
It needs a configured build with compile_commands.json:

    python3 tools/ci/check_float_to_string.py [build-dir]

With no build-dir it takes the first of build/, build-release/ and ../build that
has compile_commands.json, and says so when there is none.

Exit 0 when there is none. Calls inside the nlohmann/json headers (its
`.items()` loops) are not ours and are skipped.
"""

import json
import os
import re
import shlex
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

FORCE = """\
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>
namespace std {
template <class T> inline string khy_checked_to_string(T v) {
    static_assert(!is_floating_point_v<T>, "KHY_TO_STRING_FLOAT");
    return to_string(v);
}
}
#define to_string(...) khy_checked_to_string(__VA_ARGS__)
"""


def find_build():
    for d in ("build", "build-release", os.path.join("..", "build")):
        d = os.path.abspath(os.path.join(ROOT, d))
        if os.path.isfile(os.path.join(d, "compile_commands.json")):
            return d
    return None


def main():
    build = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else find_build()
    if not build or not os.path.isfile(os.path.join(build, "compile_commands.json")):
        print("check_float_to_string: no compile_commands.json; configure a build first, or name its folder:",
              "python3 tools/ci/check_float_to_string.py BUILD_DIR", file=sys.stderr)
        return 2
    print("check_float_to_string: build", build)
    commands = json.load(open(os.path.join(build, "compile_commands.json")))
    mentions = subprocess.run(["grep", "-rl", "to_string", "engine", "games", "demos", "tests", "tools", "--include=*.cpp", "--include=*.h"],
                              cwd=ROOT, capture_output=True, text=True).stdout.split()
    wanted = set(mentions)
    jobs = [e for e in commands if os.path.relpath(e["file"], ROOT) in wanted and e["file"].endswith(".cpp")]
    with tempfile.TemporaryDirectory() as tmp:
        force = os.path.join(tmp, "force.h")
        open(force, "w").write(FORCE)

        def run(e):
            args, skip, out = shlex.split(e["command"]), False, []
            for a in args:
                if skip:
                    skip = False
                elif a == "-o":
                    skip = True
                elif a != "-c":
                    out.append(a)
            out += ["-fsyntax-only", "-include", force, "-w", "-fmax-errors=0"]
            r = subprocess.run(out, cwd=e["directory"], capture_output=True, text=True)
            return r.stderr.split("\n")

        found = set()
        with ThreadPoolExecutor(os.cpu_count() or 4) as pool:
            for lines in pool.map(run, jobs):
                for l in lines:
                    m = re.match(r"(\S+?):(\d+):\d+:\s+required from here", l)
                    if not m or not m.group(1).startswith(ROOT):
                        continue
                    path, n = os.path.relpath(m.group(1), ROOT), int(m.group(2))
                    if "std::to_string" in open(os.path.join(ROOT, path), errors="replace").read().split("\n")[n - 1]:
                        found.add((path, n))
    for path, n in sorted(found):
        print(f"{path}:{n}: std::to_string of a float or double: use khy::floatText (khy/Text.h)")
    print("check_float_to_string:", "FAILED" if found else "OK", f"({len(jobs)} files compiled)")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
