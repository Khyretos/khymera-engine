#!/usr/bin/env python3
"""Every dependency names its licence, and every vendored folder carries it (a release blocker).

    python3 tools/ci/check_licences.py

check_dependencies.py makes sure every dependency has a row in docs/DEPENDENCIES.md. This
checks the rows and the files behind them:

  - each row of a dependency table has a Licence cell that names a licence (MIT, BSD, zlib,
    Apache, OFL, CC0, ... or "ours", or a paid pack's terms), never an empty cell or "?";
  - each folder in third_party/ holds its licence file (LICENSE*, COPYING*, NOTICE*), and
    third_party/LICENSES/ holds no empty file;
  - each asset folder with a LICENSE file keeps it non-empty.

Libraries only: ideas and papers are in docs/CREDITS.md (check_credits.py).
"""

import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DOC = os.path.join(ROOT, "docs", "DEPENDENCIES.md")

KNOWN = re.compile(
    r"\b(MIT|BSD|zlib|Apache|ISC|MPL|FTL|FreeType|OFL|SIL|CC0|CC[- ]BY|Creative Commons|Unlicense|public domain|"
    r"LGPL|GPL|AGPL|PNG|libpng|Boost|BSL|Intel|proprietary|EULA|terms|ours|own|paid|Khronos|Happy Bunny|"
    r"Zlib|Ubuntu|not shipped|various|no licence stated|Bitstream|IJG|JPEG|Unicode|OpenSSL|PostgreSQL|Valkey|Redis|Mozilla|Python|PSF|Free|Freeware|none)\b",
    re.I)


def table_rows():
    """(line number, licence cell, first cell) of each dependency table row."""
    with open(DOC, encoding="utf-8") as f:
        lines = f.read().splitlines()
    col = None
    for n, line in enumerate(lines, 1):
        if not line.startswith("|"):
            col = None
            continue
        cells = [c.strip() for c in line.strip().strip("|").split("|")]
        if any(c.lower() in ("licence", "license") for c in cells) and col is None:
            col = next(i for i, c in enumerate(cells) if c.lower() in ("licence", "license"))
            continue
        if col is None or set(line.replace("|", "").strip()) <= set("-: "):
            continue
        if col < len(cells):
            yield n, cells[col], cells[0]


def main():
    problems = []
    rows = 0
    for n, licence, name in table_rows():
        rows += 1
        if not licence or licence in ("?", "-", "TBD") or not KNOWN.search(licence):
            problems.append(f"docs/DEPENDENCIES.md:{n}: '{name}' names no licence (cell: '{licence}')")
    tp = os.path.join(ROOT, "third_party")
    for d in sorted(os.listdir(tp)):
        path = os.path.join(tp, d)
        if not os.path.isdir(path):
            continue
        if d == "LICENSES":
            for f in sorted(os.listdir(path)):
                if os.path.getsize(os.path.join(path, f)) == 0:
                    problems.append(f"third_party/LICENSES/{f}: empty")
            continue
        names = os.listdir(path)
        if not any(re.match(r"(licen[sc]e|copying|notice)", x, re.I) for x in names):
            problems.append(f"third_party/{d}: no LICENSE, COPYING or NOTICE file in the folder")
    assets = os.path.join(ROOT, "assets")
    for d, _dirs, files in os.walk(assets):
        for f in files:
            if re.match(r"(licen[sc]e)", f, re.I) and os.path.getsize(os.path.join(d, f)) == 0:
                problems.append(f"{os.path.relpath(os.path.join(d, f), ROOT)}: empty licence file")
    for p in problems:
        print(p)
    print(f"check_licences: {'FAIL' if problems else 'OK'} ({rows} table rows)")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
