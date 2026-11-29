#!/usr/bin/env python3
"""Puts a web export of a game (tools/packaging/web_export.py) on the website's Play page.

    python3 tools/packaging/web/site_demo.py dist/web/starter_game docs/website/demo

The website serves it under a content security policy that runs no inline script, so the page's own script and
style become files beside it. The zip is left out. Prints the files and the size of what is downloaded.
"""

import pathlib
import re
import shutil
import sys


def main(argv):
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    export, demo = map(pathlib.Path, argv)
    if not (export / "index.html").is_file():
        print(f"site_demo: no index.html in {export}", file=sys.stderr)
        return 1
    for old in demo.iterdir():
        if old.name not in ("README.md", ".gitignore"):
            shutil.rmtree(old) if old.is_dir() else old.unlink()
    for item in export.iterdir():
        if item.suffix == ".zip":
            continue
        (shutil.copytree if item.is_dir() else shutil.copy2)(item, demo / item.name)

    page = (demo / "index.html").read_text(encoding="utf-8")
    scripts = []

    def move_script(match):
        scripts.append(match.group(1))
        name = f"page-{len(scripts)}.js"
        (demo / name).write_text(match.group(1), encoding="utf-8")
        return f'<script src="{name}"></script>'

    def move_style(match):
        (demo / "page.css").write_text(match.group(1), encoding="utf-8")
        return '<link rel="stylesheet" href="page.css">'

    page = re.sub(r"<script>(.*?)</script>", move_script, page, flags=re.S)
    page = re.sub(r"<style>(.*?)</style>", move_style, page, flags=re.S)
    # The one handler written into the page: no right-click menu over the game.
    handler = ' oncontextmenu="event.preventDefault()"'
    if handler in page:
        page = page.replace(handler, "")
        (demo / "page-menu.js").write_text("document.getElementById('canvas').addEventListener('contextmenu', (e) => e.preventDefault());\n",
                                           encoding="utf-8")
        page = page.replace('<script src="kke-isolation.js"></script>', '<script src="page-menu.js"></script>\n<script src="kke-isolation.js"></script>', 1)
    left = re.findall(r"<script(?![^>]*\bsrc=)[^>]*>|<style|\son[a-z]+=", page)
    if left or not scripts:
        print(f"site_demo: the export's page changed, inline code is left: {left}", file=sys.stderr)
        return 1
    (demo / "index.html").write_text(page, encoding="utf-8")
    files = sorted(p for p in demo.rglob("*") if p.is_file() and p.name not in ("README.md", ".gitignore"))
    for p in files:
        print(f"{p.stat().st_size:>11}  {p.relative_to(demo).as_posix()}")
    print(f"site_demo: {sum(p.stat().st_size for p in files) / 1e6:.1f} MB in {demo}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
