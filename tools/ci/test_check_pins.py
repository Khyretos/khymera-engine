#!/usr/bin/env python3
"""check_pins.py reads every pin we wrote and reports a library set behind on purpose (task 102h)."""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_pins as c  # noqa: E402


class CheckPins(unittest.TestCase):
    def test_every_pin_is_found_in_the_repository(self):
        for name, rel, pattern, *_ in c.PINS:
            self.assertIsNotNone(c.read_pin(rel, pattern), name)

    def test_sqlite_file_name_number(self):
        self.assertEqual(c.sqlite_code("3.54.1"), "3540100")
        self.assertEqual(c.sqlite_code("3.9.12"), "3091200")

    def test_a_library_behind_on_purpose_is_reported(self):
        ours = {n: c.read_pin(rel, p) for n, rel, p, *_ in c.PINS}

        def upstream(url, kind, tag_pattern):
            if "sqlite" in url:
                return "3.99.0"                      # newer than ours: behind
            if "tracy" in url:
                return ours["Tracy client"]          # the same: up to date
            if "bc7enc" in url:
                return None                          # cannot ask
            return ours[next(n for n, _, _, u, _, _ in c.PINS if u == url)]

        rows = {r[0]: r[3] for r in c.check(ask=upstream)}
        self.assertEqual(rows["SQLite"], "BEHIND")
        self.assertEqual(rows["Tracy client"], "up to date")
        self.assertEqual(rows["bc7enc"], "could not ask")
        self.assertEqual(rows["luacheck"], "up to date")

    def test_a_pin_that_is_gone_is_said_so(self):
        rows = c.check(ask=lambda *a: "x", pins=[("X", "README.md", r"no such pin (\d+)", "https://example.org/x", "head", None)])
        self.assertTrue(rows[0][3].startswith("no pin found"))


if __name__ == "__main__":
    unittest.main()
