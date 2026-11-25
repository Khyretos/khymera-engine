#!/usr/bin/env python3
"""Tests for check_capture_log.py (task 46c): python3 -W error tools/ci/test_check_capture_log.py"""
import os
import subprocess
import sys
import tempfile
import unittest

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "check_capture_log.py")


def run(text):
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, "run.log")
        if text is not None:
            with open(path, "w", encoding="utf-8") as f:
                f.write(text)
        r = subprocess.run([sys.executable, "-W", "error", TOOL, path], capture_output=True, text=True, check=False)
        return r.returncode, r.stdout


class CaptureLog(unittest.TestCase):
    def test_a_clean_log_passes(self):
        code, out = run("[info] Player: motion verifier at the end: ok\n[info] frame 2400\n")
        self.assertEqual(code, 0, out)
        self.assertIn("clean", out)

    def test_the_stand_in_warning_fails(self):
        code, out = run("[warn] Player: UAL2.fbx not in build/bin/assets/animations: vault and climb use stand-in poses\n")
        self.assertEqual(code, 1)
        self.assertIn("stand-in", out)

    def test_the_engines_own_warning_fails(self):
        code, _ = run("[warn] ASSET WARNING: UAL2.fbx not found: climbs and vaults use stand-in poses\n")
        self.assertEqual(code, 1)

    def test_missing_asset_wording_fails(self):
        for line in ("[warn] missing asset: sounds/boom.ogg", "[warn] UAL2.fbx not found (assets/animations, or the pack)",
                     "[info] UAL2.fbx not found: one sword swing for everything"):
            self.assertEqual(run(line + "\n")[0], 1, line)

    def test_an_empty_or_missing_log_fails(self):
        self.assertEqual(run("")[0], 1)
        self.assertEqual(run(None)[0], 1)

    def test_no_arguments_is_a_usage_error(self):
        r = subprocess.run([sys.executable, "-W", "error", TOOL], capture_output=True, text=True, check=False)
        self.assertEqual(r.returncode, 2)


if __name__ == "__main__":
    unittest.main()
