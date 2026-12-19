#!/usr/bin/env python3
"""check_readme_programs.py fails for a program the README does not name, or whose own README does not start with its command."""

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
        text = self.readme().replace("./khy demo cloth`", "./khy demo clothes`")
        found = c.problems(text)
        self.assertEqual(len(found), 1, found)
        self.assertIn("demos/cloth_demo", found[0])
        self.assertIn("./khy demo cloth", found[0])

    def test_a_game_missing_from_the_readme_is_named(self):
        text = self.readme().replace("./khy game racing`", "")
        found = c.problems(text)
        self.assertEqual(len(found), 1, found)
        self.assertIn("games/racing", found[0])

    def test_the_showcase_starts_as_khy_demo_and_a_demo_drops_its_suffix(self):
        self.assertEqual(c.expected("games/showcase"), "./khy game khy_demo")
        self.assertEqual(c.expected("demos/water_demo"), "./khy demo water")
        self.assertEqual(c.expected("games/scribble_dungeon"), "./khy editor scribble_dungeon")

    def test_every_folders_own_readme_starts_with_its_command(self):
        found = [p for folder in c.folders() for p in c.own_problems(folder)]
        self.assertEqual(found, [])

    def test_a_command_only_further_down_its_own_readme_is_named(self):
        text = "# Voxels\n\nWorlds.\n\n## Controls\n\nKeys.\n\n## Run it\n\n```sh\n./khy demo voxel\n```\n"
        found = c.own_problems("demos/voxel_demo", text)
        self.assertEqual(len(found), 1, found)
        self.assertIn("demos/voxel_demo/README.md", found[0])
        self.assertIn("./khy demo voxel", found[0])

    def test_the_program_itself_in_the_first_section_counts_and_a_fenced_heading_does_not_end_it(self):
        text = "# Voxels\n\n## Run it\n\n```sh\n## a comment, not a heading\n./demos/voxel_demo\n```\n\n## Controls\n"
        self.assertEqual(c.own_problems("demos/voxel_demo", text), [])
        text = "# Racing\n\n## Run it\n\n```\n./build/bin/games/racing\n```\n\n## Controls\n"
        self.assertEqual(c.own_problems("games/racing", text), [])

    def test_art_packs_named_only_further_down_are_named(self):
        text = "# Voxels\n\n## Run it\n\n./khy demo voxel\n\n## Controls\n\n## Assets\n\nPut the packs in assets/synty.\n"
        found = c.own_problems("demos/voxel_demo", text)
        self.assertEqual(len(found), 1, found)
        self.assertIn("art packs", found[0])
        text = text.replace("./khy demo voxel", "KHY_ASSETS_DIR=~/Synty ./khy demo voxel")
        self.assertEqual(c.own_problems("demos/voxel_demo", text), [])

    def test_lua_only_folders_start_with_the_program_that_runs_them_and_a_library_needs_none(self):
        self.assertEqual(c.run_commands("demos/two_d_demo"), ["./games/starter_game"])
        self.assertEqual(c.run_commands("games/first_lua_game"), ["./games/khy_demo"])
        self.assertEqual(c.own_problems("games/command_kit", "# Command kit\n"), [])
        self.assertIn("./khy demo crowd", c.run_commands("demos/crowd_demo"))
        self.assertIn("./demos/crowd_demo", c.run_commands("demos/crowd_demo"))


if __name__ == "__main__":
    unittest.main()
