#!/usr/bin/env python3
"""The manual beside the showcase page, with every video: showcase/manual/ (task 226, rebuilt as a book).

  python3 tools/docs_site/manual_page.py --showcase DIR [--files DIR]... [--out FILE] [--tasks TASKS.md]

Builds the manual (tools/docs_site/book.py) into the folder next to FILE (default DIR/manual.html, so DIR/manual/),
with the showcase's videos and pictures on its pages and in "Videos and proof", and writes FILE as a link to it, so
the old address (showcase/manual.html) still opens the manual. --files adds media folders (the Recent work
pictures, the project files); --tasks is accepted for old command lines and not needed any more: the showcase page
(index.html, build_showcase.py) is the task list with its proof.

Everything is linked where it lies, so the folder opens straight from disk (file://) with no copies of the videos.
"""
import argparse
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import book  # noqa: E402


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--showcase", required=True, help="the showcase folder")
    ap.add_argument("--files", action="append", default=[], help="another folder with videos and pictures")
    ap.add_argument("--tasks", help="(not needed any more)")
    ap.add_argument("--out", help="the page that opens the manual (default SHOWCASE/manual.html)")
    a = ap.parse_args(argv)
    showcase = Path(a.showcase).resolve()
    out = Path(a.out).resolve() if a.out else showcase / "manual.html"
    folder = out.parent / "manual"
    media = [str(Path(f)) for f in a.files]
    if (showcase / "recent").is_dir():
        media.insert(0, str(showcase / "recent"))
    b = book.build(folder, showcase=str(showcase), media=media)
    href = os.path.relpath(folder / "index.html", out.parent).replace(os.sep, "/")
    out.write_text(f'<!doctype html><meta charset="utf-8"><title>Khymera manual</title><meta http-equiv="refresh" content="0; url={href}">'
                   f'<a href="{href}">The Khymera manual</a>\n', encoding="utf-8")
    print(f"manual: {len(b.order)} pages in {folder}; {out.name} opens it")
    return 0


if __name__ == "__main__":
    sys.exit(main())
