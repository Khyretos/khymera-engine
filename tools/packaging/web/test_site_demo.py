#!/usr/bin/env python3
"""The website's copy of a web export: the packs are locked, and what the page's script says opens them again."""

import contextlib
import gzip
import io
import json
import pathlib
import re
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import site_demo  # noqa: E402


def export(folder):
    """A small stand-in for tools/packaging/web_export.py's output, with the real page."""
    page = (HERE / "index.html").read_text(encoding="utf-8")
    for mark, value in (("@TITLE@", "Game"), ("@GAME@", "game"), ("@LATE@", "true"), ("@SIZES@", "{}")):
        page = page.replace(mark, value)
    folder.mkdir()
    (folder / "index.html").write_text(page, encoding="utf-8")
    packs = {"game.data.gz": bytes(range(256)) * 300 + b"tail", "game.late1.gz": b"later" * 1000}
    for name, data in packs.items():
        (folder / name).write_bytes(data)
    (folder / "game.wasm.gz").write_bytes(b"program")
    return packs


@unittest.skipUnless(shutil.which("openssl"), "no openssl program")
class SiteDemo(unittest.TestCase):
    def run_it(self, *extra):
        with contextlib.redirect_stdout(io.StringIO()):
            return site_demo.main([str(self.export), str(self.demo), *extra])

    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.export = pathlib.Path(temp.name) / "export"
        self.demo = pathlib.Path(temp.name) / "demo"
        self.demo.mkdir()
        self.packs = export(self.export)

    def test_locked_packs_open_again(self):
        self.assertEqual(self.run_it(), 0)
        page = (self.demo / "index.html").read_text(encoding="utf-8")
        name = re.search(r'<script src="(load-[0-9a-f]+\.js)"></script>', page).group(1)
        self.assertLess(page.index(name), page.index("page-1.js"))
        script = (self.demo / name).read_text(encoding="utf-8")
        a, b = re.search(r"a = bytes\('([0-9a-f]+)'\), b = bytes\('([0-9a-f]+)'\)", script).groups()
        key = bytes(x ^ y for x, y in zip(bytes.fromhex(a), bytes.fromhex(b)))
        files = json.loads(re.search(r"const files = (\{.*\});", script).group(1))
        self.assertEqual(sorted(files), sorted(self.packs))
        for pack, data in self.packs.items():
            self.assertFalse((self.demo / pack).exists(), pack)
            locked = self.demo / files[pack]["u"]
            self.assertNotEqual(locked.read_bytes()[:64], data[:64])
            opened = subprocess.run(["openssl", "enc", "-d", "-aes-256-ctr", "-K", key.hex(), "-iv", files[pack]["v"], "-in", str(locked)],
                                    check=True, capture_output=True).stdout
            self.assertEqual(opened, data, pack)
        self.assertEqual((self.demo / "game.wasm.gz").read_bytes(), b"program")

    def test_shared_folder_keeps_a_common_pack_once(self):
        shared = self.demo.parent / "site" / "p"
        keyfile = self.demo.parent / "build.key"
        pages = []
        later = b"fonts and skies" * 400
        for n, name in enumerate(("one", "two")):
            (self.export / "game.late1.gz").write_bytes(gzip.compress(later, mtime=1000 + n))  # exported at another time
            folder = shared.parent / "all" / name
            if name == "two":
                (self.export / "game.data.gz").write_bytes(b"another game" * 999)
            with contextlib.redirect_stdout(io.StringIO()):
                self.assertEqual(site_demo.main([str(self.export), str(folder), "--shared", str(shared), "--key", str(keyfile)]), 0)
            script = next(folder.glob("load-*.js")).read_text(encoding="utf-8")
            pages.append((folder, script, json.loads(re.search(r"const files = (\{.*\});", script).group(1))))
        self.assertEqual(len(list(shared.iterdir())), 3)  # two games' data, one common later pack
        self.assertEqual(pages[0][2]["game.late1.gz"], pages[1][2]["game.late1.gz"])
        key = bytes.fromhex(keyfile.read_text())
        with contextlib.redirect_stderr(io.StringIO()):  # a key inside the site would be served: refused
            self.assertEqual(site_demo.main([str(self.export), str(shared.parent / "all" / "x"), "--shared", str(shared),
                                             "--key", str(shared.parent / "p.key")]), 2)
        folder, _, files = pages[1]
        entry = files["game.data.gz"]
        opened = subprocess.run(["openssl", "enc", "-d", "-aes-256-ctr", "-K", key.hex(), "-iv", entry["v"], "-in",
                                 str((folder / entry["u"]).resolve())], check=True, capture_output=True).stdout
        self.assertEqual(opened, b"another game" * 999)

    def test_every_build_gets_new_names_and_open_leaves_them(self):
        names = []
        for _ in range(2):
            self.assertEqual(self.run_it(), 0)
            names.append(sorted(p.name for p in (self.demo / "p").iterdir()))
        self.assertFalse(set(names[0]) & set(names[1]))
        self.assertEqual(self.run_it("--open"), 0)
        self.assertFalse((self.demo / "p").exists())
        self.assertEqual((self.demo / "game.data.gz").read_bytes(), self.packs["game.data.gz"])


if __name__ == "__main__":
    unittest.main()
