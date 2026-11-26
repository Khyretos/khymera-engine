#!/usr/bin/env python3
"""No deprecated VMA memory-usage value in the engine or its games (task 115).

    python3 tools/ci/check_vma_usage.py

VMA deprecated VMA_MEMORY_USAGE_GPU_ONLY, CPU_ONLY, CPU_TO_GPU, GPU_TO_CPU and CPU_COPY in favour of
VMA_MEMORY_USAGE_AUTO (and AUTO_PREFER_DEVICE / AUTO_PREFER_HOST) plus a host-access flag. Buffers
go through kke::BufferMemory (Device, Staging, Upload, Readback); images and other direct
allocations use VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE. This fails if an old value is written in
C or C++ source under engine/, demos/, games/, tools/ or tests/.
"""

import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OLD = re.compile(r"VMA_MEMORY_USAGE_(GPU_ONLY|CPU_ONLY|CPU_TO_GPU|GPU_TO_CPU|CPU_COPY)\b")
EXT = {".cpp", ".h", ".hpp", ".cc", ".mm"}
TOPS = ["engine", "demos", "games", "tools", "tests", "kke"]
SKIP = ("/third_party/", "/build", "/_deps/")


def scan(root=ROOT, tops=TOPS):
    found = []
    for top in tops:
        base = os.path.join(root, top)
        for dirpath, _dirs, names in os.walk(base):
            if any(s in dirpath + "/" for s in SKIP):
                continue
            for name in names:
                if os.path.splitext(name)[1] not in EXT:
                    continue
                path = os.path.join(dirpath, name)
                with open(path, encoding="utf-8", errors="replace") as f:
                    for n, line in enumerate(f, 1):
                        if OLD.search(line):
                            found.append(f"{os.path.relpath(path, root)}:{n}: {line.strip()}")
    return found


def main():
    found = scan()
    for line in found:
        print(line)
    print(f"check_vma_usage: {'FAIL' if found else 'OK'}")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
