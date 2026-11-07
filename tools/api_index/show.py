"""Prints a table's bindings with their C++ bodies, for writing their docs.

    python3 tools/api_index/show.py physics [maxlines]
"""

import os
import sys

import common
import lua_scan


def main():
    table = sys.argv[1]
    maxlines = int(sys.argv[2]) if len(sys.argv) > 2 else 30
    b = lua_scan.scan()
    for (t, n), e in sorted(b.items()):
        if t != table:
            continue
        path, line = e["sources"][0].rsplit(":", 1)
        with open(os.path.join(common.ROOT, path), encoding="utf-8") as f:
            code = f.read()
        lines = code.split("\n")
        start = int(line) - 1
        blank = lua_scan._strip_strings_and_comments(code)
        off = sum(len(l) + 1 for l in lines[:start])
        body = lua_scan._body_after(code, blank, off)
        body_lines = body.split("\n") if body else lines[start:start + 3]
        # comments right above the binding
        above = []
        i = start - 1
        while i >= 0 and lines[i].strip().startswith("//"):
            above.insert(0, lines[i].strip())
            i -= 1
        print(f"=== {t}.{n}  [{e['side']}] {e['sources'][0]}")
        if e.get("cpp_doc"):
            print("  cpp:", e["cpp_doc"])
        for a in above:
            print("  " + a)
        print("  " + lines[start].strip()[:200])
        for l in body_lines[1:maxlines]:
            print("  " + l.rstrip()[:180])
        if len(body_lines) > maxlines:
            print(f"  ... ({len(body_lines) - maxlines} more lines)")


if __name__ == "__main__":
    main()
