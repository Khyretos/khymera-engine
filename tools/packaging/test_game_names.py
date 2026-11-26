"""A game whose name has spaces, quotes or letters outside plain English: every launcher of its export starts it
(tools/packaging/appimage_game.sh, make_msi.py, export_game.py's own check)."""
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
from unittest import mock

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import export_game  # noqa: E402
import make_msi  # noqa: E402

NAMES = ("My Flat Game", "Tom's \"Own\" $HOME game", "Café Ünï ゲーム")


def program(path):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text('#!/bin/sh\necho "started $1 in $(pwd)"\n', encoding="utf-8")
    path.chmod(0o755)


class Names(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.base = pathlib.Path(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    @unittest.skipIf(os.name == "nt" or not (shutil.which("mksquashfs") and shutil.which("unsquashfs")), "needs squashfs-tools")
    def test_the_appimage_starts_it(self):
        runtime = self.base / "runtime-file"
        runtime.write_bytes(b"R" * 4096)
        (self.base / "LICENSES-runtime.txt").write_text("licences")
        for i, name in enumerate(NAMES):
            with self.subTest(name=name):
                folder = self.base / f"linux{i}" / name
                program(folder / name)
                (folder / "runtime").mkdir()
                (folder / "runtime" / "isolated").write_text("x")
                (folder / "THIRD_PARTY_LICENSES.txt").write_text("x")
                image = self.base / f"out{i}" / f"{name}.AppImage"
                env = {**os.environ, "PATH": os.environ["PATH"]}
                made = subprocess.run(["bash", str(HERE / "appimage_game.sh"), "--runtime", str(runtime), "--out", str(image), "--title", name,
                                       str(folder), name], capture_output=True, text=True, env=env)
                if made.returncode != 0 and "desktop entry" in made.stderr:
                    self.fail(made.stderr)
                self.assertEqual(made.returncode, 0, made.stderr)
                app = self.base / f"app{i}"
                subprocess.run(["unsquashfs", "-quiet", "-no-progress", "-o", "4096", "-d", str(app), str(image)], check=True, capture_output=True)
                data = self.base / f"data{i}"
                ran = subprocess.run([str(app / "AppRun"), "two words"], capture_output=True, text=True,
                                     env={"PATH": os.environ["PATH"], "HOME": str(self.base), "XDG_DATA_HOME": str(data)})
                self.assertEqual((ran.returncode, ran.stdout), (0, f"started two words in {data / name}\n"), ran.stderr)

    def test_the_exports_check_starts_it_the_way_a_friend_does(self):
        folder = self.base / "My Flat Game"
        program(folder / "My Flat Game")
        self.assertEqual(export_game.launcher(folder, "My Flat Game"), folder / "My Flat Game")
        program(folder / "play.sh")
        self.assertEqual(export_game.launcher(folder, "My Flat Game"), folder / "play.sh")

    def test_the_installer_description_keeps_the_name(self):
        for name in NAMES:
            with self.subTest(name=name):
                folder = self.base / "windows" / str(NAMES.index(name))
                program(folder / f"{name}.exe")
                wxs = self.base / "a.wxs"
                make_msi.write_wxs(folder, name, name, "2026-11-26", wxs)
                tree = ET.parse(wxs)
                ns = "{http://schemas.microsoft.com/wix/2006/wi}"
                self.assertEqual(tree.find(f"{ns}Product").get("Name"), name)
                self.assertIn(f"{name}.exe", [f.get("Name") for f in tree.iter(f"{ns}File")])

    def test_every_windows_program_reads_utf8_names(self):
        # Without it a Windows game in "Café" or in C:\\Users\\Zoë does not find its own files (proven on the test PC).
        root = HERE.parents[1]
        self.assertIn(">UTF-8</activeCodePage>", (root / "assets" / "branding" / "kk-utf8.manifest").read_text(encoding="utf-8"))
        self.assertIn('1 24 "kk-utf8.manifest"', (root / "assets" / "branding" / "kk-utf8.rc").read_text(encoding="utf-8"))
        self.assertIn("target_sources(${_t} PRIVATE ${CMAKE_SOURCE_DIR}/assets/branding/kk-utf8.rc)", (root / "CMakeLists.txt").read_text(encoding="utf-8"))

    def test_a_name_the_installer_tool_cannot_pack_is_said_plainly(self):
        name = "Ghost ゲーム"
        folder = self.base / name
        program(folder / f"{name}.exe")
        crashed = subprocess.CompletedProcess([], 139, "", "")
        with mock.patch.object(make_msi.subprocess, "run", return_value=crashed), mock.patch.object(make_msi.shutil, "which", return_value="/usr/bin/wixl"):
            with self.assertRaises(SystemExit) as said:
                make_msi.main(["--folder", str(folder), "--game", name, "--title", name, "--out", str(self.base / "out" / "g.msi")])
        self.assertIn("cannot pack some names", str(said.exception))
        self.assertIn(name, str(said.exception))


if __name__ == "__main__":
    unittest.main()
