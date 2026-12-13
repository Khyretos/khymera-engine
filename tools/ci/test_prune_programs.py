#!/usr/bin/env python3
"""Tests for tools/packaging/prune_programs.cmake (G655): a removed game or demo's old program leaves bin/."""
import os
import shutil
import subprocess
import tempfile
import unittest

SCRIPT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "packaging", "prune_programs.cmake")


def configure(bin_dir, made):
    """What the end of a configure does: prune against the last list, then write this one."""
    out = subprocess.run(["cmake", f"-DKHY_PRUNE_LIST={bin_dir}/.programs-made", f"-DKHY_PRUNE_MADE={';'.join(made)}",
                          f"-DKHY_PRUNE_BIN={bin_dir}", "-P", SCRIPT], capture_output=True, text=True, check=True)
    return out.stdout + out.stderr


def program(bin_dir, rel):
    path = os.path.join(bin_dir, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w") as f:
        f.write("old program\n")
    return path


@unittest.skipUnless(shutil.which("cmake"), "cmake runs the step")
class PrunePrograms(unittest.TestCase):
    def setUp(self):
        self.bin = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.bin)

    def test_a_removed_demos_old_program_is_deleted(self):
        walk = program(self.bin, "demos/walk_demo")
        gone = program(self.bin, "demos/old_demo")
        configure(self.bin, ["demos/walk_demo", "demos/old_demo", "games/kd"])
        log = configure(self.bin, ["demos/walk_demo", "games/kd"])  # old_demo left the tree
        self.assertFalse(os.path.exists(gone))
        self.assertTrue(os.path.exists(walk))
        self.assertIn("removed bin/demos/old_demo: no target makes it any more", log)

    def test_a_hand_made_copy_stays(self):
        copy = program(self.bin, "demos/crowd_demo_before")
        configure(self.bin, ["demos/crowd_demo"])
        configure(self.bin, ["demos/crowd_demo"])
        self.assertTrue(os.path.exists(copy))

    def test_the_first_configure_removes_nothing_and_writes_the_list(self):
        keep = program(self.bin, "games/older")
        log = configure(self.bin, ["games/kd"])
        self.assertTrue(os.path.exists(keep))
        self.assertNotIn("removed", log)
        with open(os.path.join(self.bin, ".programs-made")) as f:
            self.assertEqual(f.read().split(), ["games/kd"])

    def test_tools_and_tests_are_left_alone(self):
        tool = program(self.bin, "tools/old_tool")
        configure(self.bin, ["tools/old_tool", "games/kd"])
        configure(self.bin, ["games/kd"])
        self.assertTrue(os.path.exists(tool))


if __name__ == "__main__":
    unittest.main()
