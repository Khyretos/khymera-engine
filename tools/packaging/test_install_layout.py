"""tools/packaging/install_layout.py: the install folder's parts, an update keeps what the person changed, and a new game
in an install is Lua only (tools/agent/kke_agent.py)."""
import json
import os
import pathlib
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
    (at / "editor" / "kke_editor").symlink_to("../games/starter_game")
    (at / "runtime" / "manual" / "index.html").write_text("<html>")
    (at / "tests" / "kke_tests").write_text("tests")
    (at / "kke").write_text("#!/bin/sh\n")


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
        for part in ("bin/editor/kke_editor", "bin/runtime/manual/index.html", "games/template/game.json", "demos",
                     "docs/index.html", "docs/ASSISTANT.md", "skills/make-a-game/SKILL.md", "config/assistant.yaml",
                     "tools/agent/kke_assistant.py", "tools/agent/kke_agent.py", "tools/runner/xdisplay.py", "tools/check_game",
                     "tools/packaging/export_game.py", "tools/packaging/art_guard.sh",
                     "AGENT-RULES.md", "README.md", "kke", "kke.cmd"):
            self.assertTrue((self.out / part).exists() or (self.out / part).is_symlink(), part)
        self.assertTrue((self.out / "bin" / "editor" / "kke_editor").is_symlink())  # the link stays a link
        self.assertFalse((self.out / "bin" / "tests").exists())
        self.assertFalse((self.out / "docs" / "website").exists())
        self.assertTrue(os.access(self.out / "kke", os.X_OK))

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

    def test_a_new_game_in_an_install_is_lua_only(self):
        self.install(demos=False)
        env = {**os.environ, "KKE_REPO": str(self.out)}
        r = subprocess.run([sys.executable, str(self.out / "tools" / "agent" / "kke_agent.py"), "new", "my_first", "--json"],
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
