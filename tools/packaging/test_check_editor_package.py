"""tools/packaging/check_editor_package.py: a made-up repository and download, whole and with each thing taken away."""
import pathlib
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import check_editor_package as check_package  # noqa: E402


def write(path, text="x"):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


class EditorPackage(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = pathlib.Path(self.tmp.name)
        self.root, self.stage = base / "repo", base / "download"
        write(self.root / "kits" / "3d_base" / "kit.json", "{}")
        write(self.root / "engine" / "src" / "modules" / "EditorExportUi.cpp",
              '// docs/ONLY_IN_A_COMMENT.md\nui::note("see docs/EXPORT.md \\"Targets\\"");\nfail("the pages are docs/NAME.md");\nui::button("Start docs/design.md");\n')
        write(self.root / "docs" / "manual" / "lesson-1.md",
              "[the editor](editor.md) [export](../EXPORT.md#targets) [web](https://example.org/a.md) [demo](../../demos/x/README.md)\n")
        write(self.root / "docs" / "manual" / "editor.md")
        write(self.root / "docs" / "EXPORT.md")
        for rel in ("games/starter_game", "python/bin/python3", "install/kits/3d_base/kit.json", "install/games/template/game.json",
                    check_package.MANNEQUIN, "runtime/manual/manual/lesson-1.html", "runtime/manual/manual/editor.html",
                    "runtime/manual/EXPORT.html"):
            write(self.stage / rel)

    def tearDown(self):
        self.tmp.cleanup()

    def check(self):
        return check_package.check(self.stage, self.root)

    def test_a_whole_download_passes(self):
        self.assertEqual(self.check(), [])

    def test_each_missing_thing_is_named(self):
        for rel in ("games/starter_game", "python/bin/python3", "install/kits/3d_base/kit.json", "install/games/template/game.json",
                    check_package.MANNEQUIN, "runtime/manual/manual/lesson-1.html", "runtime/manual/manual/editor.html",
                    "runtime/manual/EXPORT.html"):
            with self.subTest(rel=rel):
                (self.stage / rel).unlink()
                problems = self.check()
                self.assertEqual(len(problems), 1, problems)
                self.assertIn(rel.rsplit("/", 1)[-1].split(".")[0], problems[0])
                write(self.stage / rel)

    def test_no_python_is_named_unless_asked_for(self):
        (self.stage / "python" / "bin" / "python3").unlink()
        problems = self.check()
        self.assertEqual(len(problems), 1, problems)
        self.assertIn("own Python", problems[0])
        self.assertEqual(check_package.check(self.stage, self.root, python=False), [])

    def test_windows_name_and_folder_front_pages(self):
        (self.stage / "games" / "starter_game").rename(self.stage / "games" / "starter_game.exe")
        (self.stage / "python" / "bin" / "python3").unlink()
        write(self.stage / "python" / "python.exe")
        self.assertEqual(self.check(), [])
        self.assertEqual(check_package.html_for("tasks/README.md", self.root), "tasks/index.html")


if __name__ == "__main__":
    unittest.main()
