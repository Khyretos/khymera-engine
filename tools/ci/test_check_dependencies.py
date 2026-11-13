#!/usr/bin/env python3
"""Tests for check_dependencies.py: it checks what git tracks, not the disk.

    python3 -W error tools/ci/test_check_dependencies.py

Each case builds a small throwaway repository with a copy of the checker
and a one-row docs/DEPENDENCIES.md, then runs the checker in it.
"""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
CHECKER = os.path.join(HERE, "check_dependencies.py")


def write(root, rel, text=""):
    path = os.path.join(root, rel)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as fh:
        fh.write(text)


def git(root, *args):
    subprocess.run(["git", "-C", root, *args], check=True, capture_output=True,
                   env={**os.environ, "GIT_AUTHOR_NAME": "t", "GIT_AUTHOR_EMAIL": "t@t",
                        "GIT_COMMITTER_NAME": "t", "GIT_COMMITTER_EMAIL": "t@t"})


class CheckDependencies(unittest.TestCase):
    def setUp(self):
        self.root = tempfile.mkdtemp(prefix="kke-checkdeps-")
        write(self.root, "tools/ci/check_dependencies.py", open(CHECKER, encoding="utf-8").read())
        write(self.root, "docs/DEPENDENCIES.md", "| `listed.png` | a listed asset |\n")
        write(self.root, "assets/textures/listed.png")
        git(self.root, "init", "-q")
        git(self.root, "add", "-A")
        git(self.root, "commit", "-q", "-m", "base")

    def tearDown(self):
        shutil.rmtree(self.root, ignore_errors=True)

    def run_checker(self):
        r = subprocess.run([sys.executable, "-W", "error",
                            os.path.join(self.root, "tools", "ci", "check_dependencies.py")],
                           capture_output=True, text=True, cwd=self.root)
        return r.returncode, r.stdout + r.stderr

    def test_clean_tree_passes(self):
        code, out = self.run_checker()
        self.assertEqual(code, 0, out)

    def test_untracked_pack_is_left_out(self):
        # Kees's own packs next to the code: excluded, ignored, or just not added.
        write(self.root, ".git/info/exclude", "assets/zips/\n")
        write(self.root, "assets/zips/POLYGON_Fantasy.zip")
        write(self.root, ".gitignore", "assets/synty/\n")
        git(self.root, "add", ".gitignore")
        git(self.root, "commit", "-q", "-m", "ignore")
        write(self.root, "assets/synty/POLYGON_Town/LICENSE.txt")
        write(self.root, "assets/synty/POLYGON_Town/Models/house.fbx")
        write(self.root, "assets/incoming/planted.png")  # untracked, not ignored
        write(self.root, "worktrees/release/CMakeLists.txt", "find_package(Planted)\n")
        code, out = self.run_checker()
        self.assertEqual(code, 0, out)

    def test_tracked_unlisted_file_still_fails(self):
        write(self.root, "assets/textures/unlisted.png")
        write(self.root, "CMakeLists.txt", "find_package(SomeLib)\n")
        git(self.root, "add", "-A")
        code, out = self.run_checker()  # staged counts as tracked
        self.assertEqual(code, 1, out)
        self.assertIn("`unlisted.png`", out)
        self.assertIn("`SomeLib`", out)

    def test_tracked_vendored_folder_counts(self):
        write(self.root, "third_party/somelib/somelib.h")
        git(self.root, "add", "-A")
        code, out = self.run_checker()
        self.assertEqual(code, 1, out)
        self.assertIn("`somelib`", out)

    def test_untracked_vendored_folder_is_left_out(self):
        write(self.root, "third_party/scratch/scratch.h")
        code, out = self.run_checker()
        self.assertEqual(code, 0, out)

    def test_deleted_tracked_file_is_skipped(self):
        os.remove(os.path.join(self.root, "assets/textures/listed.png"))
        code, out = self.run_checker()
        self.assertEqual(code, 0, out)

    def test_without_git_it_walks_the_disk(self):
        # An unpacked source archive: no .git, so everything on disk counts.
        shutil.rmtree(os.path.join(self.root, ".git"))
        write(self.root, "assets/textures/unlisted.png")
        code, out = self.run_checker()
        self.assertEqual(code, 1, out)
        self.assertIn("`unlisted.png`", out)


if __name__ == "__main__":
    unittest.main()
