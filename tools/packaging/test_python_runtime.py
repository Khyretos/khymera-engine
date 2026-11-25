"""tools/packaging/python_runtime.py: the pinned runtime is checked before it is kept or used, and unpacks into
STAGE/python/ without the parts no tool of the engine uses. No network: made-up archives stand in for the real ones."""
import contextlib
import hashlib
import io
import pathlib
import sys
import tarfile
import tempfile
import unittest
import zipfile

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import python_runtime as rt  # noqa: E402


class Runtime(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.base = pathlib.Path(self.tmp.name)
        self.cache = self.base / "cache"
        self.cache.mkdir()
        self.pins = {k: dict(v) for k, v in rt.PINS.items()}

    def tearDown(self):
        rt.PINS.clear()
        rt.PINS.update(self.pins)
        self.tmp.cleanup()

    def pin(self, platform, data):
        rt.PINS[platform] = {**rt.PINS[platform], "sha256": hashlib.sha256(data).hexdigest()}
        return rt.PINS[platform]["file"]

    def linux_archive(self):
        buf = io.BytesIO()
        with tarfile.open(fileobj=buf, mode="w:gz") as t:
            def add(name, text="x", link=None):
                info = tarfile.TarInfo(name)
                if link:
                    info.type, info.linkname = tarfile.SYMTYPE, link
                    t.addfile(info)
                    return
                data = text.encode()
                info.size, info.mode = len(data), 0o755
                t.addfile(info, io.BytesIO(data))
            add("python/bin/python3.13", "program")
            add("python/bin/python3", link="python3.13")
            add("python/bin/pip3", "pip")
            add("python/lib/python3.13/os.py", "os")
            add("python/lib/python3.13/LICENSE.txt", "PSF")
            add("python/lib/python3.13/test/test_os.py", "t")
            add("python/lib/python3.13/tkinter/__init__.py", "tk")
            add("python/include/Python.h", "h")
        return buf.getvalue()

    def test_a_missing_or_changed_file_is_refused(self):
        with self.assertRaisesRegex(rt.RuntimeUnavailable, "fetch linux"):
            rt.cached("linux", self.cache)
        (self.cache / rt.PINS["linux"]["file"]).write_bytes(b"something else")
        with self.assertRaisesRegex(rt.RuntimeUnavailable, "not the pinned file"):
            rt.cached("linux", self.cache)

    def test_a_download_is_kept_only_when_its_sum_is_the_pinned_one(self):
        data = b"the real thing"
        name = self.pin("windows", data)
        asked = []

        def opener(body):
            def open_(url, timeout=0):
                asked.append(url)
                return contextlib.closing(io.BytesIO(body))
            return open_

        with self.assertRaisesRegex(rt.RuntimeUnavailable, "not kept"):
            rt.fetch("windows", self.cache, say=lambda m: None, opener=opener(b"tampered"))
        self.assertEqual(list(self.cache.iterdir()), [])
        got = rt.fetch("windows", self.cache, say=lambda m: None, opener=opener(data))
        self.assertEqual((got.name, got.read_bytes()), (name, data))
        rt.fetch("windows", self.cache, say=lambda m: None, opener=opener(b"never asked"))
        self.assertEqual(len(asked), 2)  # the second good call found it in the cache

    def test_linux_unpacks_without_what_the_tools_never_use(self):
        data = self.linux_archive()
        (self.cache / self.pin("linux", data)).write_bytes(data)
        stage = self.base / "stage"
        stage.mkdir()
        program = rt.unpack("linux", self.cache, stage, say=lambda m: None)
        self.assertEqual(program, stage / "python" / "bin" / "python3")
        self.assertTrue(program.is_symlink() and program.exists())
        self.assertTrue((stage / "python/lib/python3.13/os.py").is_file())
        for gone in ("include", "bin/pip3", "lib/python3.13/test", "lib/python3.13/tkinter"):
            self.assertFalse((stage / "python" / gone).exists(), gone)
        self.assertEqual(rt.licence(stage).read_text(), "PSF")

    def test_windows_unpacks_into_python_and_refuses_unsafe_paths(self):
        def zipped(names):
            buf = io.BytesIO()
            with zipfile.ZipFile(buf, "w") as z:
                for n in names:
                    z.writestr(n, "x")
            return buf.getvalue()

        stage = self.base / "stage"
        stage.mkdir()
        data = zipped(["python.exe", "python313.zip", "LICENSE.txt"])
        (self.cache / self.pin("windows", data)).write_bytes(data)
        self.assertEqual(rt.unpack("windows", self.cache, stage, say=lambda m: None), stage / "python" / "python.exe")
        self.assertEqual(rt.licence(stage), stage / "python" / "LICENSE.txt")
        data = zipped(["../outside.txt", "python.exe"])
        (self.cache / self.pin("windows", data)).write_bytes(data)
        with self.assertRaisesRegex(rt.RuntimeUnavailable, "unsafe"):
            rt.unpack("windows", self.cache, stage, say=lambda m: None)
        self.assertFalse((self.base / "outside.txt").exists())


if __name__ == "__main__":
    unittest.main()
