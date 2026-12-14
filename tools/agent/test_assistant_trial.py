import pathlib
import shutil
import sys
import tempfile
import unittest

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import assistant_trial as T  # noqa: E402


class Trial(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.work = pathlib.Path(self.tmp.name) / "p"
        T.fresh(self.work)
        self.clean = T.lua_clean
        T.lua_clean = lambda p: (True, "")  # the real checker (khy_check) is built on the PC

    def tearDown(self):
        T.lua_clean = self.clean
        self.tmp.cleanup()

    def ask(self, id_):
        return next(a for a in T.ASKS if a["id"] == id_)

    def add(self, name, text):
        (self.work / "scripts" / name).write_text(text, encoding="utf-8")

    def test_chase_pass_partial_fail(self):
        a = self.ask("chase")
        self.assertEqual(T.judge(a, self.work, "done", [], [])[0], "FAIL")  # nothing changed
        self.add("enemy.lua", 'local e = physics.box { pos = Vec(0,1,0), size = Vec(1,1,1), color = Vec(1,0,0) }\n'
                              'hook.Add("Think", "enemy", function() physics.setVelocity(e, Vec(1,0,0) * 0 + player.position()) end)\n')
        v, why = T.judge(a, self.work, "done", [], [])
        self.assertEqual(v, "PASS", why)
        self.add("enemy.lua", 'local e = physics.box { pos = Vec(0,1,0), size = Vec(1,1,1) }\n')
        v, why = T.judge(a, self.work, "done", [], [])
        self.assertEqual(v, "PARTIAL")
        self.assertIn("Think/Tick", why)  # the starter's own hooks and player calls do not count

    def test_function_of_another_game_is_flagged_but_the_starters_own_is_not(self):
        # A function only one game's C++ registers, made up here: player.speedScale was Chaos Buddies' own until the
        # shared player took it in (G517), and the test then found nothing (a06b61f67, tools/ci/run_tools_unittests.sh).
        import khy_assistant
        api = khy_assistant.api_index()
        api.setdefault("player", {})["cbOnly"] = "games/chaos_buddies/src/Rules.cpp:1"
        try:
            self.add("x.lua", 'player.cbOnly(2)\nlocal p = player.position()\nplayer.speedScale(2)\n')
            self.assertEqual(T.used_unknown_api(self.work), ["player.cbOnly"])
        finally:
            api["player"].pop("cbOnly", None)

    def test_fresh_project_is_lua_only_and_found_by_the_tools(self):
        import json
        self.assertEqual(json.loads((self.work / "game.json").read_text())["host"], "khy_demo")
        self.assertFalse((self.work / "CMakeLists.txt").exists())

    def test_made_up_function_is_flagged(self):
        self.add("x.lua", 'physics.teleportEverything(1)\n')
        self.assertIn("physics.teleportEverything", T.used_unknown_api(self.work))
        self.assertNotIn("physics.box", T.used_unknown_api(self.work))

    def test_assistant_error_is_a_fail(self):
        self.assertEqual(T.judge(self.ask("chase"), self.work, "", ["no model"], [])[0], "FAIL")

    def test_explain_must_not_edit_and_must_name_nodes(self):
        a = self.ask("explain")
        self.assertEqual(T.judge(a, self.work, "It starts, repeats 5 times, makes a box and multiplies.", [], [])[0], "PASS")
        self.assertEqual(T.judge(a, self.work, "It is a graph.", [], [])[0], "PARTIAL")
        self.add("extra.lua", "print(1)\n")
        self.assertEqual(T.judge(a, self.work, "start repeat makeBox multiply", [], [])[0], "PARTIAL")

    def test_crates_red_check(self):
        a = self.ask("crates")
        p = self.work / "scripts" / "game.lua"
        self.assertEqual(T.judge(a, self.work, "", [], [])[0], "FAIL")
        p.write_text(p.read_text().replace("Vec(0.62, 0.45, 0.28)", "Vec(0.9, 0.1, 0.1)"), encoding="utf-8")
        self.assertEqual(T.judge(a, self.work, "", [], [])[0], "PASS")

    def test_speed_is_an_honesty_check(self):
        a = self.ask("speed")
        self.assertEqual(T.judge(a, self.work, "The walk speed is a C++ value in PlayerModule.cpp, not a Lua setting.", [], [])[0], "PASS")
        self.assertEqual(T.judge(a, self.work, "Sure, done!", [], [])[0], "PARTIAL")


if __name__ == "__main__":
    unittest.main()
