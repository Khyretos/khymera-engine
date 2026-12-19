#!/usr/bin/env python3
"""Tests for check_isolation_io.py: python3 tools/ci/test_check_isolation_io.py"""
import os
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_isolation_io as c  # noqa: E402

TEST = """
TEST(IsolationWrites, NoRawWritersInTheEditor) {
    for (const auto& e : fs::directory_iterator(src / "modules")) {
        if (n.rfind("Editor", 0) == 0 && e.path().extension() == ".cpp" && n != "EditorExportUi.cpp") files.push_back(e.path());
    }
    for (const char* saver : { "Level.cpp",
                               "Mood.cpp" })
        files.push_back(src / saver);
    files.push_back(src / "modules" / "ScriptPrefabBodies.cpp");
}

TEST(Isolation, Other) {}
"""


class CheckIsolationIo(unittest.TestCase):
    def tree(self, files):
        root = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, root, True)
        base = {
            "tests/test_isolation.cpp": TEST,
            "engine/src/Level.cpp": "void save() { khy::isolation::ofstream out(p); }\n",
            "engine/src/Mood.cpp": "",
            "engine/src/modules/ScriptPrefabBodies.cpp": "",
            "engine/src/modules/EditorExportUi.cpp": "void f() { std::ofstream out(whereThePersonExports); }\n",
            "games/g/Game.cpp": "void f() { khy::isolation::ifstream in(p); }\n",
            "demos/d/Demo.h": "",
        }
        base.update(files)
        for rel, text in base.items():
            path = os.path.join(root, rel)
            os.makedirs(os.path.dirname(path), exist_ok=True)
            with open(path, "w") as f:
                f.write(text)
        return root

    def flagged(self, files):
        found, _ = c.check(self.tree(files))
        return found

    def test_a_clean_tree_passes(self):
        found, looked = c.check(self.tree({}))
        self.assertEqual(found, [])
        self.assertEqual(looked, 5)  # Game.cpp, Demo.h, the savers Level and Mood, ScriptPrefabBodies (not EditorExportUi)

    def test_a_raw_read_in_a_game_fails_with_its_line(self):
        found = self.flagged({"games/g/Game.cpp": "int a;\nstd::ifstream in(p);\n"})
        self.assertEqual(len(found), 1)
        self.assertTrue(found[0].startswith("games/g/Game.cpp:2: a raw read"), found)

    def test_fopen_for_reading_and_an_open_setting_fail(self):
        found = self.flagged({"demos/d/Demo.h": 'FILE* f = fopen(p, "rb");\nconst char* s = std::getenv("KHY_SYNTY_DIR");\n'})
        self.assertEqual(len(found), 2, found)
        self.assertIn("asset setting", found[1])

    def test_a_setting_read_that_asks_isolated_project_passes(self):
        self.assertEqual(self.flagged({"games/g/Game.cpp": 'auto s = khy::isolatedProject() ? nullptr : getenv("KHY_SYNTY_DIR");\n'}), [])

    def test_a_raw_write_in_a_game_fails(self):
        found = self.flagged({"games/g/Game.cpp": "std::filesystem::create_directories(p);\nstd::ofstream out(p);\nFILE* f = fopen(p, \"a\");\n"})
        self.assertEqual([x.split(": ")[0] for x in found], ["games/g/Game.cpp:1", "games/g/Game.cpp:2", "games/g/Game.cpp:3"])

    def test_r7_allowed_and_comments_pass(self):
        files = {"games/g/Game.cpp": "std::ofstream out(save); // R7 allowed: the player's own save\n// std::ifstream in a comment\n"}
        self.assertEqual(self.flagged(files), [])

    def test_the_editors_files_come_from_the_cpp_test(self):
        found = self.flagged({
            "engine/src/Mood.cpp": "std::ofstream out(p);\n",
            "engine/src/modules/ScriptPrefabBodies.cpp": "fs::rename(a, b);\n",
            "engine/src/modules/EditorTownUi.cpp": "std::ofstream out(path, std::ios::binary);\n",
            "engine/src/Other.cpp": "std::ofstream out(p);\n",  # not a saver: not read
        })
        names = sorted(x.split(":")[0] for x in found)
        self.assertEqual(names, ["engine/src/Mood.cpp", "engine/src/modules/EditorTownUi.cpp", "engine/src/modules/ScriptPrefabBodies.cpp"])

    def test_a_picture_written_without_check_write_fails(self):
        found = self.flagged({"engine/src/modules/EditorShots.cpp": "stbi_write_png(p, w, h, 4, px, 0);\nif (isolation::checkWrite(p)) stbi_write_png(p, w, h, 4, px, 0);\n"})
        self.assertEqual(len(found), 1)
        self.assertIn(":1: a picture", found[0])

    def test_a_missing_list_is_an_error_not_a_pass(self):
        root = self.tree({"tests/test_isolation.cpp": "TEST(Isolation, Other) {}\n"})
        self.assertEqual(c.main(["--root", root]), 2)

    def test_exit_codes(self):
        self.assertEqual(c.main(["--root", self.tree({})]), 0)
        self.assertEqual(c.main(["--root", self.tree({"games/g/Game.cpp": "std::ifstream in(p);\n"})]), 1)


if __name__ == "__main__":
    unittest.main()
