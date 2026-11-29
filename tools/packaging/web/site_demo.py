#!/usr/bin/env python3
"""Puts a web export of a game (tools/packaging/web_export.py) on the website's Play page.

    python3 tools/packaging/web/site_demo.py dist/web/starter_game docs/website/demo [--open]

The website serves it under a content security policy that runs no inline script, so the page's own script and
style become files beside it. The zip is left out. Prints the files and the size of what is downloaded.

The game's file packs (.data.gz and .lateN.gz) are locked: encrypted (AES-256-CTR, with the openssl program),
kept under names that are new on every build, and opened by the page itself while it loads; the player does
nothing extra. This makes copying them more work, not impossible: the page that opens them has to hold the key.
--open leaves them as the export wrote them.
"""

import json
import pathlib
import re
import secrets
import shutil
import subprocess
import sys

# The script that opens the locked packs; the page's download() asks window.kkePacks (tools/packaging/web/index.html).
LOCK_SCRIPT = """\
'use strict';
(() => {
  const bytes = (hex) => Uint8Array.from(hex.match(/../g), (h) => parseInt(h, 16));
  const a = bytes('@A@'), b = bytes('@B@');
  let key = null;
  const files = @FILES@;
  window.kkePacks = {};
  for (const [name, f] of Object.entries(files)) {
    window.kkePacks[name] = {
      url: f.u,
      open: async (data) => {
        key = key || crypto.subtle.importKey('raw', a.map((v, i) => v ^ b[i]), 'AES-CTR', false, ['decrypt']);
        return crypto.subtle.decrypt({ name: 'AES-CTR', counter: bytes(f.v), length: 64 }, await key, data);
      },
    };
  }
})();
"""


def lock(demo):
    """Encrypts the demo's packs into p/ and writes the script that opens them; returns that script's name."""
    packs = sorted(demo.glob("*.data.gz")) + sorted(demo.glob("*.late*.gz"))
    if not packs:
        raise SystemExit("site_demo: no .data.gz in the export, nothing to lock")
    key, mask = secrets.token_bytes(32), secrets.token_bytes(32)
    (demo / "p").mkdir()
    files = {}
    for pack in packs:
        start = secrets.token_bytes(8) + bytes(8)  # the counter block: a random half, then a count from zero
        url = f"p/{secrets.token_urlsafe(18)}.bin"
        subprocess.run(["openssl", "enc", "-aes-256-ctr", "-K", key.hex(), "-iv", start.hex(), "-in", str(pack), "-out", str(demo / url)],
                       check=True)
        files[pack.name] = {"u": url, "v": start.hex()}
        pack.unlink()
    name = f"load-{secrets.token_hex(6)}.js"
    half = bytes(k ^ m for k, m in zip(key, mask))
    script = LOCK_SCRIPT.replace("@A@", half.hex()).replace("@B@", mask.hex()).replace("@FILES@", json.dumps(files))
    (demo / name).write_text(script, encoding="utf-8")
    return name


def main(argv):
    locked = "--open" not in argv
    argv = [a for a in argv if a != "--open"]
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
    if locked:
        if not any("window.kkePacks" in script for script in scripts):
            print("site_demo: this export's page cannot open locked packs (export it again, or pass --open)", file=sys.stderr)
            return 1
        mark = '<script src="kke-saves.js"></script>'
        if mark not in page:
            print("site_demo: the export's page changed, no place for the pack script", file=sys.stderr)
            return 1
        page = page.replace(mark, f'{mark}\n<script src="{lock(demo)}"></script>', 1)
    (demo / "index.html").write_text(page, encoding="utf-8")
    files = sorted(p for p in demo.rglob("*") if p.is_file() and p.name not in ("README.md", ".gitignore"))
    for p in files:
        print(f"{p.stat().st_size:>11}  {p.relative_to(demo).as_posix()}")
    print(f"site_demo: {sum(p.stat().st_size for p in files) / 1e6:.1f} MB in {demo}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
