#!/usr/bin/env python3
"""Follows every link and picture of the built manual: the page or file must be there, and a "#section" must be an id on that page.

    python3 tools/docs_site/check_manual_links.py [BOOK_DIR]

BOOK_DIR is a folder tools/docs_site/book.py wrote (default: one is built in a temporary folder). It reads what a reader's browser would: each
.html page's href and src. Links to the web (http:, mailto:) are not followed. tools/docs_site/manual.py check runs this on the book it builds.
book.py itself notices a link that names no page of docs/; this also finds what only shows in the pages it writes (a "#section" that is not
there, a link its page frame adds). Standard library only.
"""
import sys
import tempfile
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import unquote, urlsplit


class Page(HTMLParser):
    def __init__(self, text):
        super().__init__(convert_charrefs=True)
        self.ids, self.links = set(), []
        self.feed(text)
        self.close()

    def handle_starttag(self, tag, attrs):
        for key, value in attrs:
            if value is None:
                continue
            if key == "id" or (key == "name" and tag == "a"):
                self.ids.add(value)
            elif key in ("href", "src", "poster"):
                self.links.append(value)


def broken(book):
    """[(page, link, why)] for every link of the pages under `book` that goes nowhere."""
    book = Path(book).resolve()
    pages = {p: Page(p.read_text(encoding="utf-8", errors="replace")) for p in sorted(book.rglob("*.html"))}
    got = []
    for page, parsed in pages.items():
        for link in parsed.links:
            parts = urlsplit(link)
            if parts.scheme or parts.netloc:
                continue
            target = (page.parent / unquote(parts.path)).resolve() if parts.path else page
            if target.is_dir():
                target = target / "index.html"
            where = page.relative_to(book).as_posix()
            if not target.is_relative_to(book):
                got.append((where, link, "outside the manual's folder"))
            elif not target.is_file():
                got.append((where, link, "no such file"))
            elif parts.fragment and target in pages and unquote(parts.fragment) not in pages[target].ids:
                got.append((where, link, "no such section on that page"))
    return got


def main(argv):
    if len(argv) > 2:
        print(__doc__.split("\n\n")[1].strip(), file=sys.stderr)
        return 2
    with tempfile.TemporaryDirectory(prefix="khy-links.") as tmp:
        if len(argv) == 2:
            book_dir = Path(argv[1])
        else:
            sys.path.insert(0, str(Path(__file__).resolve().parent))
            import book
            book_dir = Path(tmp) / "manual"
            book.build(book_dir)
        found = broken(book_dir)
        count = sum(1 for _ in book_dir.rglob("*.html"))
    for page, link, why in found:
        print(f"{page}: {link}: {why}", file=sys.stderr)
    print(f"manual links: {count} pages, {len(found)} broken")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
