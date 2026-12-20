#!/usr/bin/env python3
"""check_cc0_build.py finds a licensed pack file and a build that is not CC0-only (task 58)."""

import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(__file__))
import check_cc0_build as c  # noqa: E402


def touch(root, rel, text=""):
    path = os.path.join(root, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write(text)


class Check(unittest.TestCase):
    def test_tracked_pack_files_are_found(self):
        got = c.tracked_problems(["assets/synty/POLYGON_Town/a.fbx", "assets/sprites/README.md", "assets/sounds/x.wav",
                                  "assets/animations/mixamo/run.fbx", "games/x/assets/models/a.fbx", "games/x/assets/MANIFEST.md",
                                  "assets/animations/UAL1_Standard.fbx", "assets/fonts/Noto.ttf"])
        self.assertEqual(len(got), 4, got)

    def test_our_own_stand_ins_and_free_assets_pass(self):
        self.assertEqual(c.tracked_problems(["demos/dungeon_demo/assets/models/torch.obj", "assets/ambience/wind_soft.flac"]), [])

    def test_a_projects_name_lists_pass(self):
        # the text lists the asset tools read (gather_assets, check_bake_complete): names only, never a pack's file
        self.assertEqual(c.tracked_problems(["demos/crowd_demo/assets/EXTRA.txt", "games/x/assets/IGNORE.txt",
                                             "games/x/assets/RUNTIME_OK.txt", "games/x/assets/MISSING_OK.txt"]), [])
        self.assertEqual(len(c.tracked_problems(["games/x/assets/OTHER.txt"])), 1)

    def test_the_repository_is_clean(self):
        files = c.tracked_files()
        if files is not None:
            self.assertEqual(c.tracked_problems(files), [])

    def test_a_cc0_build_passes_and_an_own_build_fails(self):
        d = tempfile.mkdtemp()
        touch(d, "CMakeCache.txt", "KHY_ASSETS:STRING=cc0\n")
        touch(d, "build.ninja", "DEFINES = -DKHY_CC0_ONLY=1\n")
        touch(d, "bin/runtime/assets/ambience/wind.flac")
        self.assertEqual(c.build_problems(d), [])
        e = tempfile.mkdtemp()
        touch(e, "CMakeCache.txt", "KHY_ASSETS:STRING=own\n")
        self.assertTrue(any("not cc0" in p for p in c.build_problems(e)))

    def test_a_pack_file_in_the_build_or_a_download_is_found(self):
        d = tempfile.mkdtemp()
        touch(d, "CMakeCache.txt", "KHY_ASSETS:STRING=cc0\n")
        touch(d, "bin/runtime/assets/synty/POLYGON_Town/a.fbx")
        self.assertEqual(len(c.build_problems(d)), 1)
        x = tempfile.mkdtemp()
        touch(x, "runtime/assets/sounds/boom.wav")
        touch(x, "runtime/assets/sprites/README.md")
        self.assertEqual(len(c.folder_problems(x)), 1)


if __name__ == "__main__":
    unittest.main()
