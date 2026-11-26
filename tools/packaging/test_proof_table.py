"""tools/packaging/proof_table.py: made-up exports and logs, the cells that need more than one log line to get right."""
import contextlib
import io
import pathlib
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import proof_table  # noqa: E402


class Table(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.base = pathlib.Path(self.tmp.name)
        self.out = self.base / "export"

    def tearDown(self):
        self.tmp.cleanup()

    def table(self, windows_line):
        for rel in ("linux/proof/proof", "windows/proof/proof.exe", "windows/proof-windows.zip"):
            path = self.out / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("x")
        log = self.base / "linux.log"
        log.write_text("== proof for linux\n  run:   Proof: not found: Mesh2Motion (assets/animations/mesh2motion) | OK: ran\n"
                       "  isolation check: proof ran 240 frames, opened 1 art files\n")
        verify = self.base / "windows.log"
        verify.write_text(windows_line + "\n")
        argv, sys.argv = sys.argv, ["proof_table.py", "--out", str(self.out), "--logs", str(log), "--windows-verify", str(verify),
                                    "--report", str(self.base / "table.md")]
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                proof_table.main()
        finally:
            sys.argv = argv
        return (self.base / "table.md").read_text()

    def row(self, text):
        return next(line for line in text.splitlines() if line.startswith("| proof |"))

    def windows(self, missing=(), empty=False):
        return str({"name": "proof", "rc": "rc 0", "warn_err": [], "missing": list(missing), "outside": [], "empty_catalog": empty})

    def test_a_pack_this_pc_does_not_have_is_no_windows_failure(self):
        text = self.table(self.windows(["[info]: not found: Mesh2Motion (assets/animations/mesh2motion, or KKE_P"]))
        self.assertTrue(self.row(text).startswith("| proof | pass | pass |"), self.row(text))
        self.assertIn("in none of its targets: Mesh2Motion", text)

    def test_any_other_missing_thing_still_fails(self):
        text = self.table(self.windows(["[info]: not found: Mixamo (assets/animations/mixamo)"]))
        self.assertTrue(self.row(text).startswith("| proof | pass | fail |"), self.row(text))

    def test_a_name_with_spaces_is_read_from_the_logs(self):
        name = "Zoë's Café"
        for rel in (f"linux/{name}/{name}", f"appimage/{name}-1-x86_64.AppImage"):
            path = self.out / rel
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text("x")
        (self.out / "windows").mkdir(parents=True, exist_ok=True)
        log = self.base / "linux.log"
        log.write_text(f"  isolation check: {name} ran 240 frames, opened 1 art files\n  AppImage check: {name} ran 150 frames, no editor\n",
                       encoding="utf-8")
        argv, sys.argv = sys.argv, ["proof_table.py", "--out", str(self.out), "--logs", str(log), "--report", str(self.base / "table.md")]
        try:
            with contextlib.redirect_stdout(io.StringIO()):
                proof_table.main()
        finally:
            sys.argv = argv
        row = next(line for line in (self.base / "table.md").read_text().splitlines() if line.startswith(f"| {name} |"))
        self.assertEqual(row, f"| {name} | pass | - | - | pass | - | - |")

    def test_art_the_scripts_do_not_find_fails_every_target_of_the_same_files(self):
        text = self.table(self.windows(empty=True))
        self.assertTrue(self.row(text).startswith("| proof | fail | fail |"), self.row(text))


if __name__ == "__main__":
    unittest.main()
