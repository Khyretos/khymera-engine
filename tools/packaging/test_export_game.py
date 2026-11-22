"""tools/packaging/export_game.py: one game's files, laid out as bin/, with a start script, and refused paid art."""
import io
import os
import sys
import tarfile
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import export_game  # noqa: E402


def touch(path, text="x", exe=False):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text)
    if exe:
        path.chmod(0o755)


class ExportGame(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.build = Path(self.tmp.name) / "build"
        b = self.build / "bin"
        touch(b / "games" / "kke_demo", exe=True)
        touch(b / "games" / "climb_race", exe=True)
        touch(b / "runtime" / "shaders" / "model.frag.spv")
        touch(b / "runtime" / "save" / "slot1.json")  # a developer's save: stays out
        touch(b / "runtime" / "imgui.ini")
        touch(b / "runtime" / "games" / "climb_race" / "level.json")  # another game's folder: stays out
        touch(b / "runtime" / "games" / "kke_demo" / "level.json")
        touch(b / "lib" / "librmlui.so")
        touch(b / "tests" / "kke_tests", exe=True)

    def tearDown(self):
        self.tmp.cleanup()

    def run_export(self, *extra):
        out = Path(self.tmp.name) / "dist"
        buf = io.StringIO()
        with redirect_stdout(buf), redirect_stderr(io.StringIO()):
            code = export_game.main(["--build", str(self.build), "--game", "kke_demo", "--out", str(out), "--version", "t1", "--json", *extra])
        return code, out, buf.getvalue()

    def test_one_game_laid_out_as_bin(self):
        rels = sorted(rel for _, rel in export_game.pick_files(self.build / "bin", "kke_demo"))
        self.assertEqual(rels, ["games/kke_demo", "lib/librmlui.so", "runtime/games/kke_demo/level.json", "runtime/shaders/model.frag.spv"])
        code, out, printed = self.run_export()
        self.assertEqual(code, 0, printed)
        plat = export_game.host_platform()
        folder = out / f"kke_demo-t1-{plat}"
        if plat != "windows":
            self.assertTrue(os.access(folder / "play.sh", os.X_OK))
            self.assertIn("games", (folder / "play.sh").read_text())
            with tarfile.open(out / f"kke_demo-t1-{plat}.tar.gz") as t:
                self.assertIn(f"kke_demo-t1-{plat}/games/kke_demo", t.getnames())
        self.assertIn('"ok": true', printed)

    def test_paid_art_and_unknown_games_are_refused(self):
        touch(self.build / "bin" / "runtime" / "assets" / "synty" / "POLYGON_Town" / "SM_Bld_01.fbx")
        code, _, printed = self.run_export()
        self.assertEqual(code, 1)
        self.assertIn("paid", printed)
        with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
            self.assertEqual(export_game.main(["--build", str(self.build), "--game", "nope", "--out", self.tmp.name]), 1)


if __name__ == "__main__":
    unittest.main()
