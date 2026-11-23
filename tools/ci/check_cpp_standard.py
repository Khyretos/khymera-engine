#!/usr/bin/env python3
"""The docs and the website name the C++ standard the engine is built with (task 102e).

    python3 tools/ci/check_cpp_standard.py

The one place is CMAKE_CXX_STANDARD in the top CMakeLists.txt. README.md, docs/index.md,
docs/BUILDING.md, tools/docs_site/mkdocs.yml and docs/website (hugo.toml, layouts) say
"C++NN" for the engine's own standard: this fails when one of them names another. A few
libraries and tools are built with another standard on purpose (CMake lists them): those
are not named in these files.
"""

import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
FILES = ["README.md", "docs/index.md", "docs/BUILDING.md", "tools/docs_site/mkdocs.yml",
         "docs/website/hugo.toml", "docs/website/layouts/index.html"]


def standard():
    with open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8") as f:
        m = re.search(r"^set\(CMAKE_CXX_STANDARD (\d+)\)", f.read(), re.M)
    return m.group(1) if m else None


def problems():
    want = standard()
    if not want:
        return ["CMakeLists.txt: no set(CMAKE_CXX_STANDARD NN) found"]
    out = []
    for rel in FILES:
        with open(os.path.join(ROOT, rel), encoding="utf-8") as f:
            for n, line in enumerate(f, 1):
                for m in re.finditer(r"C(?:\+\+|%2B%2B)-?(\d\d)", line):
                    if m.group(1) != want:
                        out.append(f"{rel}:{n}: says C++{m.group(1)}, the engine is built with C++{want} (CMakeLists.txt)")
    return out


def main():
    found = problems()
    for p in found:
        print(p)
    print(f"check_cpp_standard: {'FAIL' if found else 'OK'} (C++{standard()})")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
