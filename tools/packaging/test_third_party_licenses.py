"""tools/packaging/third_party_licenses.py writes what third_party_licenses.sh writes, without bash (G841)."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import third_party_licenses  # noqa: E402

SCRIPT = Path(__file__).resolve().with_name("third_party_licenses.sh")


def touch(path, text):
    path.parent.mkdir(parents=True, exist_ok=True)
    with open(path, "w", newline="") as f:
        f.write(text)


class ThirdPartyLicenses(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.deps = Path(self.tmp.name) / "_deps"
        touch(self.deps / "somelib-src" / "LICENSE", "SomeLib is under the MIT licence\r\nline two\r\n")
        touch(self.deps / "freetype-src" / "LICENSE.TXT", "FreeType: FTL or GPL\n")
        touch(self.deps / "freetype-src" / "docs" / "FTL.TXT", "The FreeType Project LICENSE\n")
        touch(self.deps / "googletest-src" / "LICENSE", "tests only, never listed\n")
        touch(self.deps / "lua-src" / "src" / "lua.h", "/* lua.h */\n\n/****\n* Copyright (C) 1994-2024 Lua.org\n*\n\n* Permission is hereby granted\n******************************/\n")
        touch(self.deps / "sqlite-src" / "sqlite3.h", "/*\n** The author disclaims copyright to this source code.\n** May you do good.\n*****************/\nint x;\n")

    def tearDown(self):
        self.tmp.cleanup()

    def test_the_parts_and_the_fetched_libraries_are_listed(self):
        text = third_party_licenses.notices("windows", self.deps)
        self.assertTrue(text.startswith("Third-party software in this build of Khymera Engine.\n"))
        self.assertIn("SomeLib is under the MIT licence\r\nline two\r\n", text)  # as the authors wrote it
        self.assertIn("The FreeType Project LICENSE", text)
        self.assertIn("Copyright (C) 1994-2024 Lua.org", text)
        self.assertIn("disclaims copyright", text)
        self.assertIn("MinGW-w64 runtime", text)
        self.assertNotIn("tests only", text)

    def test_the_script_orders_by_byte_whatever_the_locale(self):
        # The guard: the script itself sets the C locale, so the comparison above cannot depend on the PC's language.
        self.assertIn("export LC_ALL=C", SCRIPT.read_text())

    def test_a_library_without_a_licence_is_an_error(self):
        (self.deps / "nolicence-src").mkdir()
        with self.assertRaises(third_party_licenses.LicenceError):
            third_party_licenses.notices("linux", self.deps)
        with self.assertRaises(third_party_licenses.LicenceError):
            third_party_licenses.notices("dos", None)

    @unittest.skipIf(os.name == "nt" or not shutil.which("bash"), "compares with the bash script")
    def test_the_same_text_as_the_bash_script(self):
        # Under a language locale, as a PC runs it (G841: en_US sorted ALS before AgX in the script, by byte in Python).
        touch(self.deps / "ALS-src" / "LICENSE", "upper case first by byte\n")
        touch(self.deps / "AgX-src" / "LICENSE", "lower case second by byte\n")
        env = dict(os.environ, LC_ALL="en_US.UTF-8", LANG="en_US.UTF-8", LC_COLLATE="en_US.UTF-8")
        for plat in ("linux", "windows", "macos", "android"):
            for deps in (self.deps, None):
                cmd = ["bash", str(SCRIPT), "--platform", plat] + (["--deps", str(deps)] if deps else [])
                r = subprocess.run(cmd, capture_output=True, env=env)
                self.assertEqual(r.returncode, 0, r.stderr)
                self.assertEqual(third_party_licenses.notices(plat, deps).encode("utf-8"), r.stdout, f"{plat} {deps}")


if __name__ == "__main__":
    unittest.main()
