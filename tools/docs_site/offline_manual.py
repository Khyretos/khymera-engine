#!/usr/bin/env python3
"""Builds the offline manual: the whole manual as a book of HTML pages that opens from the program's folder.

    python3 tools/docs_site/offline_manual.py OUT_DIR

The build runs this into bin/runtime/manual/ (CMakeLists.txt, khy_manual); the editor's Help > Manual (Shift+F1)
opens OUT_DIR/index.html and its Search Everything reads OUT_DIR/search.js. No server, no internet.

It is tools/docs_site/book.py with no showcase videos (a play folder carries no showcase): the same book the website
is, with every page of docs/, the Lua and C++ reference, the demos and the pictures in docs/. Standard library only.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import book  # noqa: E402


def build(out_dir):
    """(pages, pictures) written to out_dir."""
    b = book.build(out_dir)
    return len(b.order), len(b.assets)


def main(argv):
    if len(argv) != 2:
        print(__doc__.split("\n\n")[1].strip(), file=sys.stderr)
        return 2
    n, pics = build(argv[1])
    print(f"offline manual: {n} pages, {pics} pictures and videos in {argv[1]}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
