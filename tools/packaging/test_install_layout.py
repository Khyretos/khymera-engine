"""tools/packaging/install_layout.py: the install folder's parts, an update keeps what the person changed, and a new game
in an install is Lua only (tools/agent/khy_agent.py)."""
import json
import os
import pathlib
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import install_layout  # noqa: E402


def fake_bin(at):
    for d in ("editor", "games", "demos", "tests", "tools", "runtime/manual", "lib"):
        (at / d).mkdir(parents=True, exist_ok=True)
    (at / "games" / "starter_game").write_text("program")
    (at / "editor" / "khy_editor").symlink_to("../games/starter_game")
    (at / "runtime" / "manual" / "index.html").write_text("<html>")
    (at / "tests" / "khy_tests").write_text("tests")
    (at / "khy").write_text("#!/bin/sh\n")


class Layout(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        base = pathlib.Path(self.tmp.name)
        self.bin = base / "bin"
        fake_bin(self.bin)
        self.out = base / "Kreative Kompas"

    def tearDown(self):
        self.tmp.cleanup()

    def install(self, **kw):
        return install_layout.layout(self.bin, self.out, log=lambda *_: None, **kw)

    def test_every_part_is_where_the_map_says(self):
        self.install()
        for part in ("bin/editor/khy_editor", "bin/runtime/manual/index.html", "games/template/game.json", "demos",
                     "docs/index.html", "docs/ASSISTANT.md", "skills/make-a-game/SKILL.md", "config/assistant.yaml",
                     "tools/agent/khy_assistant.py", "tools/agent/khy_agent.py", "tools/runner/xdisplay.py", "tools/check_game",
                     "tools/packaging/export_game.py", "tools/packaging/runtime_layout.py", "tools/packaging/third_party_licenses.py",
                     "tools/packaging/art_guard.sh", "tools/packaging/private_only.txt",
                     "AGENT-RULES.md", "README.md", "khy", "khy.cmd"):
            self.assertTrue((self.out / part).exists() or (self.out / part).is_symlink(), part)
        self.assertTrue((self.out / "bin" / "editor" / "khy_editor").is_symlink())  # the link stays a link
        self.assertFalse((self.out / "bin" / "tests").exists())
        self.assertFalse((self.out / "docs" / "website").exists())
        self.assertTrue(os.access(self.out / "khy", os.X_OK))

    def test_a_folder_with_the_persons_own_things_is_never_erased(self):  # R23
        theirs = [self.out / d / "mine.txt" for d in ("bin", "docs", "tools", "kits", "photos")]
        for f in theirs:
            f.parent.mkdir(parents=True)
            f.write_text("mine")
        with self.assertRaises(SystemExit):
            self.install()
        for f in theirs:
            self.assertEqual(f.read_text(), "mine")
        self.assertEqual(len(list(self.out.iterdir())), len(theirs))  # and nothing was added

    def test_an_update_keeps_the_persons_own_kit(self):
        self.install()
        kit = self.out / "kits" / "my_kit" / "kit.json"
        kit.parent.mkdir()
        kit.write_text("{}")
        (self.out / ".khy-install").unlink()  # an install from before the mark is still known by its launcher
        self.install()
        self.assertTrue(kit.exists())
        self.assertTrue((self.out / ".khy-install").exists())

    def test_the_tools_that_were_installed_start_there(self):
        """File > Export Game was dead in every install: export_game.py had come without the two files it imports (22 Dec 2026)."""
        self.install()
        for tool in ("packaging/export_game.py", "agent/khy_agent.py", "agent/khy_assistant.py"):
            p = subprocess.run([sys.executable, str(self.out / "tools" / tool), "--help"], cwd=self.out, capture_output=True, text=True,
                               env={k: v for k, v in os.environ.items() if k not in ("PYTHONPATH", "KHY_REPO")})
            self.assertEqual(p.returncode, 0, f"{tool}: {p.stderr[-600:]}")

    def test_without_the_manual_and_the_demos(self):
        self.install(manual=False, demos=False)
        self.assertFalse((self.out / "bin" / "runtime" / "manual").exists())
        self.assertFalse((self.out / "demos").exists())
        self.assertFalse((self.out / "bin" / "demos").exists())
        self.assertFalse((self.out / "docs" / "index.html").exists())

    def test_an_update_keeps_what_the_person_changed(self):
        self.install()
        (self.out / "config" / "assistant.yaml").write_text("models: []  # mine\n")
        (self.out / "skills" / "make-a-game" / "SKILL.md").write_text("my own way")
        (self.out / "games" / "my_game").mkdir()
        (self.out / "games" / "my_game" / "game.json").write_text("{}")
        (self.out / "bin" / "stale").write_text("old program")
        self.install()
        self.assertIn("mine", (self.out / "config" / "assistant.yaml").read_text())
        self.assertEqual((self.out / "skills" / "make-a-game" / "SKILL.md").read_text(), "my own way")
        self.assertTrue((self.out / "games" / "my_game" / "game.json").exists())
        self.assertFalse((self.out / "bin" / "stale").exists())  # the programs are replaced as a whole

    def fake_source(self, git):
        """A source checkout with a project that holds its own files and what this PC added: pack art and a save."""
        src = pathlib.Path(self.tmp.name) / "source"
        for rel, text in (("games/template/game.json", "{}"), ("games/mine/README.md", "mine"), ("kits/blank/kit.json", "{}"),
                          ("demos/one/game.json", "{}"), ("docs/index.md", "# docs"), ("docs/skills/s/SKILL.md", "skill"),
                          ("tools/agent/khy_agent.py", ""), ("tools/agent/assistant.example.yaml", "models: []\n"),
                          ("tools/lessons/x.py", ""), ("tools/runner/x.py", ""), ("tools/check_game", ""),
                          ("tools/new_game.cmake", ""), ("tools/launcher/khy.sh", ""), ("tools/packaging/export_game.py", ""),
                          ("tools/packaging/runtime_layout.py", ""), ("tools/packaging/third_party_licenses.py", ""),
                          ("tools/packaging/art_guard.sh", ""), ("tools/packaging/private_only.txt", "")):
            (src / rel).parent.mkdir(parents=True, exist_ok=True)
            (src / rel).write_text(text)
        if git:
            subprocess.run(["git", "init", "-q", str(src)], check=True)
            subprocess.run(["git", "-C", str(src), "add", "-A"], check=True)
        for rel in ("games/template/assets/synty/Pack/wall.fbx", "games/template/assets/animations/UAL2.fbx",
                    "demos/one/assets/unity-store/animal.fbx", "games/mine/assets/sounds/a.wav", "games/mine/notes-of-this-pc.txt"):
            (src / rel).parent.mkdir(parents=True, exist_ok=True)
            (src / rel).write_text("not for anyone else")
        return src

    def with_source(self, src, **kw):
        before, install_layout.ROOT = install_layout.ROOT, src
        try:
            self.install(**kw)
        finally:
            install_layout.ROOT = before
        return sorted(p.relative_to(self.out).as_posix() for p in self.out.rglob("*") if p.is_file() or p.is_symlink())

    def test_only_the_repositorys_own_files_go_in(self):
        got = self.with_source(self.fake_source(git=True), payload=True)
        self.assertIn("games/mine/README.md", got)
        self.assertEqual([f for f in got if "assets/" in f or "notes-of-this-pc" in f], [])

    def test_without_git_the_pack_folders_still_stay_out(self):
        got = self.with_source(self.fake_source(git=False), payload=True)
        self.assertIn("games/mine/notes-of-this-pc.txt", got)  # no list of the repository's files to go by
        self.assertEqual([f for f in got if "assets/" in f], [])

    def test_a_projects_run_logs_never_ship(self):
        # BUILD n76: games/*/logs/editor-run.log (the editor writes one at each start) kept coming back
        for git in (True, False):
            with self.subTest(git=git):
                src = self.fake_source(git=False)
                for rel in ("games/mine/logs/editor-run.log", "games/mine/crash.log"):
                    (src / rel).parent.mkdir(parents=True, exist_ok=True)
                    (src / rel).write_text("a run")
                if git:
                    subprocess.run(["git", "init", "-q", str(src)], check=True)
                    subprocess.run(["git", "-C", str(src), "add", "-f", "."], check=True)  # even when someone added them
                got = self.with_source(src, payload=True)
                self.assertEqual([f for f in got if f.endswith(".log") or "/logs/" in f], [])
                shutil.rmtree(src)
                shutil.rmtree(self.out, ignore_errors=True)

    def test_the_kits_own_sounds_go_in_and_other_sounds_stay_out(self):
        for git in (True, False):
            with self.subTest(git=git):
                src = self.fake_source(git=False)
                ours = ("kits/3d_base/assets/sounds/kenney/step.ogg", "kits/3d_base/assets/sounds/kenney/License-impact.txt")
                theirs = ("kits/3d_base/assets/sounds/paid.ogg", "games/template/assets/sounds/kenney/a.ogg")
                for rel in ours + theirs:
                    (src / rel).parent.mkdir(parents=True, exist_ok=True)
                    (src / rel).write_text("a sound")
                if git:
                    subprocess.run(["git", "init", "-q", str(src)], check=True)
                    subprocess.run(["git", "-C", str(src), "add", "kits", "games/template/game.json"], check=True)
                    (src / "kits/3d_base/assets/sounds/kenney/added-on-this-pc.ogg").write_text("not for anyone else")
                got = self.with_source(src, payload=True, editor_only=True)
                self.assertEqual([f for f in got if "sounds/" in f], sorted(ours))
                shutil.rmtree(src)
                shutil.rmtree(self.out, ignore_errors=True)

    def test_every_file_a_shipped_kit_lists_is_in_the_payload(self):
        """The real kits, laid out as a download: New project copies each file kit.json lists, and fails on a missing one."""
        out = pathlib.Path(self.tmp.name) / "kits-out"
        install_layout.copy_tree(install_layout.ROOT / "kits", out, sources=True, kits=True)
        missing = [f"{kit.parent.name}: {name}" for kit in sorted(out.glob("*/kit.json"))
                   for name in json.loads(kit.read_text()).get("include", []) if not (kit.parent / name).is_file()]
        self.assertEqual(missing, [])

    def test_the_editors_own_download_has_no_games_or_demos(self):
        got = self.with_source(self.fake_source(git=True), payload=True, editor_only=True)
        self.assertEqual([f for f in got if f.startswith(("games/", "demos/"))], ["games/template/game.json"])
        self.assertIn("kits/blank/kit.json", got)

    def test_with_its_own_python_the_assistant_config_is_json(self):
        (self.bin / "python" / "bin").mkdir(parents=True)
        (self.bin / "python" / "bin" / "python3").write_text("program")
        self.install()
        self.assertFalse((self.out / "config" / "assistant.yaml").exists())
        config = json.loads((self.out / "config" / "assistant.json").read_text())
        self.assertTrue(config["models"])
        self.assertTrue((self.out / "bin" / "python" / "bin" / "python3").is_file())
        self.assertIn("bin\\python\\python.exe", (self.out / "khy.cmd").read_text())

    def test_a_new_game_in_an_install_is_lua_only(self):
        self.install(demos=False)
        env = {**os.environ, "KHY_REPO": str(self.out)}
        r = subprocess.run([sys.executable, str(self.out / "tools" / "agent" / "khy_agent.py"), "new", "my_first", "--json"],
                           capture_output=True, text=True, env=env, check=False)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        game = self.out / "games" / "my_first"
        manifest = json.loads((game / "game.json").read_text())
        self.assertEqual((manifest["id"], manifest["title"], manifest["host"]), ("local.my_first", "My First", "starter_game"))
        self.assertFalse((game / "src").exists())
        self.assertFalse((game / "CMakeLists.txt").exists())
        self.assertTrue((game / "scripts" / "game.lua").exists())


if __name__ == "__main__":
    unittest.main()
