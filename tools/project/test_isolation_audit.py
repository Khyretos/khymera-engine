#!/usr/bin/env python3
"""isolation_audit.py records a program that does not finish in time and goes on with the next one (R7 audit of b61: one
timed-out program, crowd_demo, used to end the whole run with a traceback)."""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import isolation_audit as ia  # noqa: E402


class AuditTimeouts(unittest.TestCase):
    def build(self, tmp):
        exe = Path(tmp) / "bin" / "games" / "slow_game"
        exe.parent.mkdir(parents=True)
        exe.write_text("")
        return Path(tmp)

    def test_a_program_that_times_out_is_recorded_not_fatal(self):
        with tempfile.TemporaryDirectory() as tmp:
            tb = self.build(tmp)
            def slow(cmd, **kw):
                raise subprocess.TimeoutExpired(cmd, kw.get("timeout"))
            with mock.patch.object(ia.subprocess, "run", slow):
                offenders, ran = ia.audit_one("slow_game", 10, tb, timeout=1)
        self.assertEqual(offenders, [])
        self.assertIsNone(ran)  # None: it did not finish

    def test_a_program_that_finishes_is_true(self):
        with tempfile.TemporaryDirectory() as tmp:
            tb = self.build(tmp)
            done = subprocess.CompletedProcess([], 0, "", "")
            with mock.patch.object(ia.subprocess, "run", lambda *a, **k: done):
                offenders, ran = ia.audit_one("slow_game", 10, tb)
        self.assertEqual((offenders, ran), ([], True))

    def test_what_it_read_before_the_timeout_still_counts(self):
        with tempfile.TemporaryDirectory() as tmp:
            tb = self.build(tmp)
            def slow(cmd, **kw):
                report = Path(kw["env"]["KHY_ISOLATE_AUDIT"])
                report.write_text("/somewhere/else/a.rml\n")
                raise subprocess.TimeoutExpired(cmd, 1)
            with mock.patch.object(ia.subprocess, "run", slow):
                offenders, ran = ia.audit_one("slow_game", 10, tb, timeout=1)
        self.assertEqual(offenders, ["/somewhere/else/a.rml"])
        self.assertIsNone(ran)


if __name__ == "__main__":
    unittest.main()
