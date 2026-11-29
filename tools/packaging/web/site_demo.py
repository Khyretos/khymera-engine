#!/usr/bin/env python3
"""Puts a web export of a game (tools/packaging/web_export.py) on the website's Play page.

    python3 tools/packaging/web/site_demo.py dist/web/starter_game docs/website/demo [--open]
    python3 tools/packaging/web/site_demo.py dist/web/physics_demo docs/website/demo/all/physics-demo \\
        --shared docs/website/demo/p --key /tmp/site-demo.key

The website serves it under a content security policy that runs no inline script, so the page's own script and
style become files beside it. The zip is left out. Prints the files and the size of what is downloaded.

The game's file packs (.data.gz and .lateN.gz) are locked: encrypted (AES-256-CTR, with the openssl program),
kept under names that are new on every build, and opened by the page itself while it loads; the player does
nothing extra. This makes copying them more work, not impossible: the page that opens them has to hold the key.
--shared DIR --key FILE is for several games on one site: their packs go to that one folder, and a pack two games
have in common (the large fonts and skies) is stored, and downloaded, once. Games locked this way share the key in
FILE (made on first use; it must be outside the site's folders).
--open leaves them as the export wrote them.
"""

import gzip
import hashlib
import hmac
import json
import os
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


def shared_key(path):
    """The key games sharing a packs folder use, made on first use."""
    if not path.is_file():
        path.write_text(secrets.token_bytes(32).hex(), encoding="ascii")
    return bytes.fromhex(path.read_text(encoding="ascii").strip())


def lock(demo, shared=None, key_file=None):
    """Encrypts the demo's packs into p/ (or the shared folder) and writes the script that opens them; returns that
    script's name."""
    packs = sorted(demo.glob("*.data.gz")) + sorted(demo.glob("*.late*.gz"))
    if not packs:
        raise SystemExit("site_demo: no .data.gz in the export, nothing to lock")
    key = shared_key(key_file) if shared else secrets.token_bytes(32)
    mask = secrets.token_bytes(32)
    folder = shared or demo / "p"
    folder.mkdir(parents=True, exist_ok=True)
    files = {}
    for pack in packs:
        if shared:
            # The same files must give the same pack, whenever they were exported: without the time and name gzip puts
            # in its header.
            data = pack.read_bytes()
            if data[:2] == b"\x1f\x8b":
                data = gzip.compress(gzip.decompress(data), compresslevel=9, mtime=0)
                pack.write_bytes(data)
            # From the content, under the folder's key: the same pack of another game becomes the same file, and two
            # different packs never share a counter.
            mark = hmac.new(key, data, hashlib.sha256).digest()
            start = mark[:8] + bytes(8)
            name = mark[8:26].hex() + ".bin"
        else:
            start = secrets.token_bytes(8) + bytes(8)  # the counter block: a random half, then a count from zero
            name = f"{secrets.token_urlsafe(18)}.bin"
        out = folder / name
        if not out.is_file():
            subprocess.run(["openssl", "enc", "-aes-256-ctr", "-K", key.hex(), "-iv", start.hex(), "-in", str(pack), "-out", str(out)],
                           check=True)
        url = pathlib.PurePath(os.path.relpath(out, demo)).as_posix()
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
    options = {}
    for name in ("--shared", "--key"):
        if name in argv:
            at = argv.index(name)
            if at + 1 >= len(argv):
                print(__doc__, file=sys.stderr)
                return 2
            options[name] = pathlib.Path(argv[at + 1]).resolve()
            argv = argv[:at] + argv[at + 2:]
    shared, key_file = options.get("--shared"), options.get("--key")
    if bool(shared) != bool(key_file):
        print("site_demo: --shared and --key go together", file=sys.stderr)
        return 2
    if shared and key_file.is_relative_to(shared.parent):
        print("site_demo: the --key file must be outside the site's folders, where it is never served", file=sys.stderr)
        return 2
    if len(argv) != 2:
        print(__doc__, file=sys.stderr)
        return 2
    export, demo = map(pathlib.Path, argv)
    demo = demo.resolve()
    if not (export / "index.html").is_file():
        print(f"site_demo: no index.html in {export}", file=sys.stderr)
        return 1
    demo.mkdir(parents=True, exist_ok=True)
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
        page = page.replace(mark, f'{mark}\n<script src="{lock(demo, shared, key_file)}"></script>', 1)
    (demo / "index.html").write_text(page, encoding="utf-8")
    files = sorted(p for p in demo.rglob("*") if p.is_file() and p.name not in ("README.md", ".gitignore"))
    for p in files:
        print(f"{p.stat().st_size:>11}  {p.relative_to(demo).as_posix()}")
    print(f"site_demo: {sum(p.stat().st_size for p in files) / 1e6:.1f} MB in {demo}")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
