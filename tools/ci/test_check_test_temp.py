#!/usr/bin/env python3
"""check_test_temp.py refuses the plain temp folder in tests and passes tempRoot, comments and marked lines."""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_test_temp as c  # noqa: E402


class CheckTestTemp(unittest.TestCase):
    def scan(self, files):
        with tempfile.TemporaryDirectory() as root:
            for rel, text in files.items():
                p = os.path.join(root, rel)
                os.makedirs(os.path.dirname(p), exist_ok=True)
                with open(p, "w", encoding="utf-8") as f:
                    f.write(text)
            old = c.ROOT
            c.ROOT = root
            try:
                return c.problems()
            finally:
                c.ROOT = old

    def test_the_plain_temp_folder_is_found(self):
        found = self.scan({"tests/test_a.cpp": 'auto d = std::filesystem::temp_directory_path() / "khy_a";\n',
                           "tests/sub/b.h": "fs::path p = fs::temp_directory_path(ec);\n"})
        self.assertEqual(len(found), 2, found)
        self.assertTrue(found[0].startswith("tests/sub/b.h:1:") or found[1].startswith("tests/sub/b.h:1:"), found)

    def test_temp_root_comments_marked_lines_and_test_env_pass(self):
        found = self.scan({"tests/test_a.cpp": 'auto d = khy_test::tempRoot() / "khy_a";\n'
                                               "// not temp_directory_path() here\n"
                                               'auto t = fs::temp_directory_path(); // system temp: the engine allows it\n'
                                               'const char* s = "temp_directory_path() in a string";\n',
                           "tests/TestEnv.h": "auto r = std::filesystem::temp_directory_path();\n",
                           "engine/src/x.cpp": "auto r = std::filesystem::temp_directory_path();\n"})
        self.assertEqual(len(found), 1, found)  # the string line: a string is not a comment, so it is refused
        self.assertTrue(found[0].startswith("tests/test_a.cpp:4:"), found)

    def test_the_repository_is_clean(self):
        self.assertEqual(c.problems(), [])


if __name__ == "__main__":
    unittest.main()
