#!/usr/bin/env python3
"""Tests build-setup/android/check_apk_commit.py: an APK with a library of another commit is refused."""
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "build-setup" / "android"))
import check_apk_commit as c  # noqa: E402


def apk(folder, stamp):
    path = Path(folder) / "game.apk"
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("lib/arm64-v8a/libgame.so", b"\x7fELF\x00build-stamp.txt\x00" + stamp + b"\x00more")
        z.writestr("lib/arm64-v8a/libogg.so", b"\x7fELF\x00")
    return path


class CheckApkCommit(unittest.TestCase):
    def test_same_commit_passes_at_any_length(self):
        with tempfile.TemporaryDirectory() as d:
            p = apk(d, b"b10a04365f")
            for commit in ("b10a043", "b10a04365", "b10a04365f", "b10a04365f0123456789"):
                self.assertEqual(c.check_apk(p, commit), "", commit)

    def test_uncommitted_edits_still_name_their_commit(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertEqual(c.check_apk(apk(d, b"b10a04365f+changes"), "b10a04365"), "")

    def test_an_older_library_is_refused(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertIn("was not built from b10a04365", c.check_apk(apk(d, b"9ee9c5e621"), "b10a04365"))

    def test_the_commit_inside_a_longer_number_does_not_count(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertNotEqual(c.check_apk(apk(d, b"00b10a04365f"), "b10a04365"), "")

    def test_an_apk_without_the_engine_is_refused(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "other.apk"
            with zipfile.ZipFile(p, "w") as z:
                z.writestr("lib/arm64-v8a/libogg.so", b"\x7fELF\x00")
            self.assertIn("no library with the engine", c.check_apk(p, "b10a04365"))

    def test_commit_read_from_a_version_name(self):
        self.assertEqual(c.commit_in_label("bumps-b10a04365"), "b10a04365")
        self.assertEqual(c.commit_in_label("2026-11-30"), "")
        self.assertEqual(c.commit_in_label("v1.2.0"), "")
        self.assertEqual(c.commit_in_label("v1.2.0-14-g9ee9c5e62"), "9ee9c5e62")


if __name__ == "__main__":
    unittest.main()
