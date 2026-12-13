#!/usr/bin/env python3
"""No test takes the plain temp folder: every scratch file comes from khy_test::tempRoot() or ownTemp() (tests/TestEnv.h).

    python3 tools/ci/check_test_temp.py

The gate runs khy_tests in several shards at once, and suite-repeat runs copies side by side. Two processes that build the
same fixed name under std::filesystem::temp_directory_path() remove each other's files mid-test (G630; GameManifestTest's
/tmp/khy_game_manifest_test under 4 shards, Windows 13 Dec; 106 test files moved to tempRoot then). tempRoot() is
temp/khy_tests_<process id>, so a name under it is this process's alone.

Refused: temp_directory_path in a .cpp or .h under tests/ (outside TestEnv.h, which makes the root), unless the line says
"system temp" (a test about the temp folder itself: the engine's own allowed folder). Comments are ignored. Exit 1 on any.
"""

import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
CALL = re.compile(r"\btemp_directory_path\s*\(")
OWN = "TestEnv.h"


def strip_comment(line):
    # Drops a // comment that is not inside a string (good enough for one line of a test).
    out, quote = [], None
    i = 0
    while i < len(line):
        ch = line[i]
        if quote:
            out.append(ch)
            if ch == "\\" and i + 1 < len(line):
                out.append(line[i + 1])
                i += 1
            elif ch == quote:
                quote = None
        elif ch in "\"'":
            quote = ch
            out.append(ch)
        elif line.startswith("//", i):
            break
        else:
            out.append(ch)
        i += 1
    return "".join(out)


def problems():
    found = []
    tests = os.path.join(ROOT, "tests")
    for here, _, files in os.walk(tests):
        for name in sorted(files):
            if not name.endswith((".cpp", ".h", ".hpp")) or name == OWN:
                continue
            path = os.path.join(here, name)
            rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
            with open(path, encoding="utf-8", errors="replace") as f:
                for n, line in enumerate(f, 1):
                    if "system temp" in line:
                        continue
                    if CALL.search(strip_comment(line)):
                        found.append(f"{rel}:{n}: {line.strip()[:140]}")
    return found


def main():
    found = problems()
    if found:
        print("check_test_temp: these tests use the plain temp folder; take khy_test::tempRoot() or khy_test::ownTemp(name) "
              "from tests/TestEnv.h (shards and repeat runs share the plain one):")
        for f in found:
            print("  " + f)
        return 1
    print("check_test_temp: no test uses the plain temp folder")
    return 0


if __name__ == "__main__":
    sys.exit(main())
