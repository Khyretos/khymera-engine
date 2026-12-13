#!/usr/bin/env python3
"""check_patch_new_files.py refuses a patch that overwrites a head file and passes a clean one (G699)."""
import os
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_patch_new_files as c  # noqa: E402

HEAD = {
    "games/g/scripts/a.lua": "".join("local a%d = %d\n" % (i, i) for i in range(20)),
    "docs/notes.md": "# Notes\n\nOne line.\n",
}


def git(cwd, *args):
    env = dict(os.environ, GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@example.invalid",
               GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@example.invalid",
               GIT_CONFIG_GLOBAL=os.devnull, GIT_CONFIG_NOSYSTEM="1")
    return subprocess.run(["git", "-c", "init.defaultBranch=main", *args], cwd=cwd, env=env,
                          check=True, capture_output=True, text=True).stdout


def write(root, files):
    for rel, text in files.items():
        p = os.path.join(root, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "w", encoding="utf-8") as f:
            f.write(text)


class CheckPatchNewFiles(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.head = os.path.join(self.tmp.name, "head")
        write(self.head, HEAD)
        self.old = c.ROOT
        c.ROOT = self.head

    def tearDown(self):
        c.ROOT = self.old
        self.tmp.cleanup()

    def patch(self, base, commits):
        """format-patch of `commits` (list of (message, {path: text or None})) on a repo holding `base`."""
        repo = os.path.join(self.tmp.name, "author%d" % len(os.listdir(self.tmp.name)))
        os.makedirs(repo)
        git(repo, "init", "-q")
        write(repo, base or {"README": "base\n"})
        git(repo, "add", "-A")
        git(repo, "commit", "-q", "-m", "base")
        for msg, files in commits:
            for rel, text in files.items():
                if text is None:
                    git(repo, "rm", "-q", rel)
                elif isinstance(text, tuple):
                    git(repo, "mv", text[1], rel)
                else:
                    write(repo, {rel: text})
                    git(repo, "add", rel)
            git(repo, "commit", "-q", "-m", msg)
        return git(repo, "format-patch", "-k", "-M", "--stdout", "HEAD~%d" % len(commits))

    def test_planted_overwrite_is_refused(self):
        # The author's base lacks a.lua (old base, no `git ls-files`), so the patch makes it new.
        text = self.patch({"docs/notes.md": HEAD["docs/notes.md"]},
                          [("Add a.lua", {"games/g/scripts/a.lua": "print('mine')\n"})])
        found = c.problems(text)
        self.assertEqual(len(found), 1, found)
        self.assertIn("games/g/scripts/a.lua", found[0])
        self.assertIn("already has it", found[0])

    def test_rename_onto_a_head_file_is_refused(self):
        text = self.patch({"docs/other.md": HEAD["docs/notes.md"]},
                          [("Move", {"docs/notes.md": ("mv", "docs/other.md")})])
        found = c.problems(text)
        self.assertEqual(len(found), 1, found)
        self.assertIn("docs/notes.md", found[0])

    def test_clean_patch_passes(self):
        a = HEAD["games/g/scripts/a.lua"].replace("local a3 = 3\n", "local a3 = 30\n")
        text = self.patch(HEAD, [("Tune a3\n\n-- a commit message line that looks like a deletion\n-x", {
            "games/g/scripts/a.lua": a, "games/g/scripts/b.lua": "return {}\n"})])
        self.assertEqual(c.problems(text), [])

    def test_rewrite_over_half_is_refused_unless_acknowledged(self):
        a = "".join("local b%d = %d\n" % (i, i) for i in range(12)) + HEAD["games/g/scripts/a.lua"][-80:]
        text = self.patch(HEAD, [("Rewrite a.lua", {"games/g/scripts/a.lua": a})])
        found = c.problems(text)
        self.assertEqual(len(found), 1, found)
        self.assertIn("over half", found[0])
        text = self.patch(HEAD, [("Rewrite a.lua\n\nRewrites: games/g/scripts/a.lua", {"games/g/scripts/a.lua": a})])
        self.assertEqual(c.problems(text), [])

    def test_small_files_and_files_made_by_the_patch_are_not_rewrites(self):
        text = self.patch(HEAD, [("Notes", {"docs/notes.md": "# Other\n"}),
                                 ("New", {"games/g/scripts/c.lua": "x\n" * 30}),
                                 ("Redo new", {"games/g/scripts/c.lua": "y\n" * 30})])
        self.assertEqual(c.problems(text), [])

    def test_delete_then_create_in_one_patch_passes(self):
        text = self.patch(HEAD, [("Drop", {"docs/notes.md": None}),
                                 ("Back", {"docs/notes.md": "# New notes\n"})])
        self.assertEqual(c.problems(text), [])

    def test_wrapping_a_file_in_a_function_is_not_a_rewrite(self):
        body = HEAD["games/g/scripts/a.lua"]
        a = "local function wrap()\n" + "".join("    " + l + "\n" for l in body.splitlines()) + "end\n"
        text = self.patch(HEAD, [("Wrap", {"games/g/scripts/a.lua": a})])
        self.assertEqual(c.problems(text), [])

    def test_allow_at_intake_passes_a_meant_overwrite(self):
        text = self.patch({}, [("Add", {"docs/notes.md": "mine\n"})])
        self.assertEqual(len(c.problems(text)), 1)
        self.assertEqual(c.problems(text, ["docs/notes.md"]), [])

    def test_a_merged_patch_is_named_as_merged(self):
        text = self.patch({}, [("Add", {"docs/notes.md": HEAD["docs/notes.md"]})])
        found = c.problems(text)
        self.assertEqual(len(found), 1, found)
        self.assertIn("merged already", found[0])

    def test_command_line_exit_codes(self):
        bad = os.path.join(self.tmp.name, "bad.patch")
        good = os.path.join(self.tmp.name, "good.patch")
        with open(bad, "w") as f:
            f.write(self.patch({}, [("Add", {"docs/notes.md": "mine\n"})]))
        with open(good, "w") as f:
            f.write(self.patch(HEAD, [("Add", {"docs/new.md": "new\n"})]))
        self.assertEqual(c.main(["--root", self.head, good]), 0)
        self.assertEqual(c.main(["--root", self.head, good, bad]), 1)


if __name__ == "__main__":
    unittest.main()
