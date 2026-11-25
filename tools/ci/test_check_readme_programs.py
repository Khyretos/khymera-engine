#!/usr/bin/env python3
"""check_readme_programs.py fails for a program the README does not name, and for nothing else."""

import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(__file__))
import check_readme_programs as c  # noqa: E402


class ReadmePrograms(unittest.TestCase):
    def readme(self):
        with open(os.path.join(c.ROOT, "README.md"), encoding="utf-8") as f:
            return f.read()

    def test_the_real_readme_passes(self):
        self.assertEqual(c.problems(), [])

    def test_a_demo_missing_from_the_readme_is_named(self):
        text = self.readme().replace("./kke demo cloth`", "./kke demo clothes`")
        found = c.problems(text)
        self.assertEqual(len(found), 1, found)
        self.assertIn("demos/cloth_demo", found[0])
        self.assertIn("./kke demo cloth", found[0])

    def test_a_game_missing_from_the_readme_is_named(self):
        text = self.readme().replace("./kke game racing`", "")
        found = c.problems(text)
        self.assertEqual(len(found), 1, found)
        self.assertIn("games/racing", found[0])

    def test_the_showcase_starts_as_kke_demo_and_a_demo_drops_its_suffix(self):
        self.assertEqual(c.expected("games/showcase"), "./kke game kke_demo")
        self.assertEqual(c.expected("demos/water_demo"), "./kke demo water")
        self.assertEqual(c.expected("games/scribble_dungeon"), "./kke editor scribble_dungeon")


if __name__ == "__main__":
    unittest.main()
