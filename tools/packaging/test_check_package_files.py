"""tools/packaging/check_package_files.py: a download without a game's own data file is named."""
import io
import pathlib
import subprocess
import sys
import tarfile
import tempfile
import unittest
import zipfile

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import check_package_files as check  # noqa: E402

REPO = {"games/duel/CMakeLists.txt": "khy_add_game(duel src/main.cpp)\n", "games/duel/src/main.cpp": "int main() {}\n", "games/duel/README.md": "duel\n",
        "games/duel/levels/gym.level.json": "gym", "games/duel/tests/a.lua": "test", "games/duel/built.txt": "x",
        "games/scribble/game.json": "scribble", "games/scribble/scripts/a.lua": "lua",
        "demos/farm/CMakeLists.txt": "khy_add_game(farm main.cpp)\n", "demos/farm/farm.json": "farm"}
GOOD = {"runtime/levels/gym.level.json": "gym", "install/games/scribble/game.json": "scribble", "install/games/scribble/scripts/a.lua": "lua",
        "install/games/duel/levels/gym.level.json": "gym"}
EXTRAS = {"runtime/farm.json": "farm"}


class PackageFiles(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = pathlib.Path(self.tmp.name)
        self.repo = self.folder("repo", REPO)
        subprocess.run(["git", "init", "-q", str(self.repo)], check=True)
        subprocess.run(["git", "-C", str(self.repo), "add", "."], check=True)

    def tearDown(self):
        self.tmp.cleanup()

    def folder(self, name, files):
        for rel, text in files.items():
            p = self.root / name / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text)
        return self.root / name

    def test_a_whole_download_passes(self):
        self.assertEqual(check.missing([self.folder("main", GOOD), self.folder("extras", EXTRAS)], self.repo, {}), [])

    def test_a_level_that_is_only_in_the_installers_part_is_named(self):
        less = {k: v for k, v in GOOD.items() if not k.startswith("runtime/")}
        self.assertEqual(check.missing([self.folder("main", less), self.folder("extras", EXTRAS)], self.repo, {}),
                         [("games/duel/levels/gym.level.json", "runtime/")])
        self.assertEqual(check.missing([self.folder("main", less), self.folder("extras", EXTRAS)], self.repo, {"games/duel/levels/gym.level.json": "why"}), [])

    def test_archives_are_read_as_they_are(self):
        with tarfile.open(self.root / "main.tar.gz", "w:gz") as t:
            for rel, text in GOOD.items():
                info = tarfile.TarInfo("./engine-v1/" + rel)
                info.size = len(text)
                t.addfile(info, io.BytesIO(text.encode()))
        with zipfile.ZipFile(self.root / "extras.zip", "w") as z:
            z.writestr("engine-v1/runtime/farm.json", "farm")
        self.assertEqual(check.missing([self.root / "main.tar.gz", self.root / "extras.zip"], self.repo, {}), [])
        self.assertEqual(check.missing([self.root / "main.tar.gz"], self.repo, {}), [("demos/farm/farm.json", "runtime/")])

    def test_paths_windows_cannot_unpack_are_named(self):
        self.assertEqual(check.windows_trouble([*GOOD, *EXTRAS, "games/console.exe", "a/.empty", "lib/libx.so.1.2", "x/" + "a" * 123]), [])
        for bad in ("a/con", "a/Aux.txt", "com1/x", "a/end.", "a /b", "a/what?.md", "a/b:c", "x/" + "a" * 124):
            self.assertEqual(len(check.windows_trouble([bad])), 1, bad)
        self.assertEqual(check.windows_trouble(["runtime/manual/index.html", "runtime/manual/Index.html"]),
                         ["runtime/manual/Index.html and runtime/manual/index.html are the same file on Windows"])

    def test_every_file_left_out_on_purpose_still_exists(self):
        for rel in check.LEFT_OUT:
            self.assertTrue((check.ROOT / rel).is_file(), rel)

    def test_both_release_workflows_run_it(self):
        for host in (".forgejo", ".github"):
            text = (check.ROOT / host / "workflows" / "release.yml").read_text(encoding="utf-8")
            self.assertEqual(text.count("check_package_files.py"), 2, host)


if __name__ == "__main__":
    unittest.main()
