"""tools/packaging/extract_probe.py: a package that hands out art is named, a sealed one is not."""
import contextlib
import io
import pathlib
import shutil
import sys
import tarfile
import tempfile
import unittest

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import extract_probe  # noqa: E402


@unittest.skipUnless(shutil.which("tar"), "needs tar")
class Probe(unittest.TestCase):
    def pack(self, files):
        base = pathlib.Path(self.tmp.name)
        shutil.rmtree(base, ignore_errors=True)
        for rel, data in files.items():
            (base / "src" / rel).parent.mkdir(parents=True, exist_ok=True)
            (base / "src" / rel).write_bytes(data)
        (base / "linux").mkdir(parents=True)
        with tarfile.open(base / "linux" / "g-linux.tar.gz", "w:gz") as t:
            t.add(base / "src", arcname="g")
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            code = extract_probe.main(["extract_probe.py", str(base)])
        return code, out.getvalue()

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()

    def tearDown(self):
        self.tmp.cleanup()

    def test_a_sealed_package_passes_and_a_loose_picture_is_named(self):
        sealed = {"runtime/assets.kkpack": b"KHYPACK1" + b"x" * 40, "runtime/assets/a.png": b"", "runtime/assets/fonts/f.ttf": b"\0\1\0\0"}
        code, said = self.pack(sealed)
        self.assertEqual(code, 0, said)
        self.assertIn("opens as art/sound: 0", said)
        code, said = self.pack({**sealed, "runtime/assets/b.dat": b"\x89PNG\r\n\x1a\n"})  # whatever its name says
        self.assertEqual(code, 1, said)
        self.assertIn("png: g/runtime/assets/b.dat", said)

    def test_no_package_is_a_failure(self):
        with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(extract_probe.main(["extract_probe.py", self.tmp.name]), 1)


if __name__ == "__main__":
    unittest.main()
