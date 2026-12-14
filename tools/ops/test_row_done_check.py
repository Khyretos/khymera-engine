#!/usr/bin/env python3
"""row_done_check.py finds a row named alone, in a range or in a list, and says none for a free row (G700)."""
import os
import subprocess
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import row_done_check as r  # noqa: E402


def has(rev):
    return subprocess.run(["git", "-C", r.ROOT, "cat-file", "-e", rev + "^{commit}"], capture_output=True).returncode == 0


class Mentions(unittest.TestCase):
    def found(self, text, row):
        return r.names(r.mentions(text), r.parse_row(row))

    def test_g_rows_alone_in_ranges_and_lists(self):
        self.assertTrue(self.found("Kees's 10 Dec editor bugs: G545-G551", "G546"))
        self.assertTrue(self.found("G545-551 fixed", "G551"))
        self.assertTrue(self.found("G34 to G36", "G35"))
        self.assertTrue(self.found("G98..G101", "G100"))
        self.assertTrue(self.found("G445, G446 and G674", "G446"))
        self.assertFalse(self.found("Kees's 10 Dec editor bugs: G545-G551", "G552"))
        self.assertFalse(self.found("G5460 and BG546", "G546"))

    def test_task_rows_alone_in_ranges_and_lists(self):
        self.assertTrue(self.found("Things made of parts (tasks 99-101): kinds", "101"))
        self.assertTrue(self.found("tasks 50-52, 222", "222"))
        self.assertTrue(self.found("tasks 149+150", "149"))
        self.assertTrue(self.found("rows 120/109", "task 109"))
        self.assertTrue(self.found("Row 101: the recipe runs", "101"))
        self.assertFalse(self.found("tasks 99-101", "102"))
        self.assertFalse(self.found("101 tests pass, 4 rows 12 m out", "101"))

    def test_sub_rows_and_letters(self):
        self.assertTrue(self.found("Task 158-36: state machines", "158-36"))
        self.assertTrue(self.found("Task 158-36: state machines", "158"))
        self.assertFalse(self.found("Task 158-36: state machines", "158-2"))
        self.assertFalse(self.found("task 158", "158-36"))
        self.assertTrue(self.found("tasks 156e + 156f", "156f"))
        self.assertFalse(self.found("tasks 156e", "156k"))

    def test_bad_row(self):
        self.assertIsNone(r.parse_row("hello"))
        self.assertEqual(r.main(["hello"]), 2)


@unittest.skipUnless(has("4001fedb8") and has("a54fcad86"), "history too shallow for the head checks")
class Head(unittest.TestCase):
    def test_row_101_is_found_through_its_range(self):
        hits, _ = r.check(r.parse_row("101"))
        self.assertTrue(any(h.startswith("4001fedb8") for h, _, _ in hits), hits)  # git abbreviates to 9 or 10 by repository size

    def test_g546_is_found_through_its_range(self):
        hits, _ = r.check(r.parse_row("G546"))
        self.assertTrue(any(h.startswith("a54fcad86") for h, _, _ in hits), hits)

    def test_a_free_row_finds_nothing(self):
        # One past the highest G row the head names anywhere, so no message can name it.
        top = max(n for h, d, s, text in r.commits("HEAD") for k, n, _, _ in r.mentions(text) if k == "G")
        top = max([top] + [n for _, _, line in r.doc_lines() for k, n, _, _ in r.mentions(line) if k == "G"])
        free = "G%d" % (top + 1)
        self.assertEqual(r.check(r.parse_row(free)), ([], []))
        self.assertEqual(r.main([free]), 1)


if __name__ == "__main__":
    unittest.main()
