"""Tests for assistant_limits.py (G134): the assistant's saved conversations read for the limits it ran into."""
import json
import pathlib
import tempfile
import unittest

import assistant_limits as al


def tool(name, result):
    return {"role": "tool", "tool_call_id": name, "name": name, "content": json.dumps(result)}


CHAT = [
    {"role": "user", "content": "make the crane taller"},
    tool("blender", {"ok": False, "error": "no tool 'blender'"}),
    tool("write", {"ok": False, "error": "write: only files in the open project's folder, or C++ and shaders of the engine ..."}),
    tool("run", {"ok": False, "error": "run: 'chaos_buddies' is another game. Your open project is `kreative_destruction`: use that name"}),
    tool("read", {"ok": True, "text": "a", "more": True, "note": "Only lines 1-80 of 900 fit in one answer: read again with start=81"}),
    {"role": "tool", "name": "find", "content": '{"ok": true, "hits": [1, 2, 3' + "... (5000 more characters cut: ask for less, a narrower pattern or a line range)"},
    tool("shot", {"ok": False, "error": "shot: the game did not start in 60 s"}),
    {"role": "user", "_internal": True, "content": "You are out of steps. In a few plain sentences: what you changed"},
    {"role": "assistant", "content": "I changed crane.lua. I can't open Blender from here, so the model stays as it is."},
    {"role": "assistant", "content": "Done: the crane is 2 m taller."},
]


class Scan(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        folder = pathlib.Path(self.dir.name) / "kreative_destruction" / ".khy" / "assistant"
        folder.mkdir(parents=True)
        (folder / "chat.json").write_text(json.dumps(CHAT), encoding="utf-8")
        (folder / "chat-20261219-1200.json").write_text(json.dumps([tool("blender", {"ok": False, "error": "no tool 'blender'"})]), encoding="utf-8")
        self.game = pathlib.Path(self.dir.name) / "kreative_destruction"

    def tearDown(self):
        self.dir.cleanup()

    def test_a_game_folder_reads_every_kept_conversation(self):
        files = al.chat_files(str(self.game))
        self.assertEqual([f.name for f in files], ["chat-20261219-1200.json", "chat.json"])

    def test_each_limit_is_counted_under_its_kind(self):
        found = al.scan(al.chat_files(str(self.game)))
        self.assertEqual(found[("missing tool", "blender")]["count"], 2)
        self.assertEqual(found[("refused", "a file outside the open project")]["count"], 1)
        self.assertEqual(found[("refused", "another game")]["count"], 1)
        self.assertEqual(found[("cut answer", "read")]["count"], 1)
        self.assertEqual(found[("cut answer", "find")]["count"], 1)
        self.assertEqual(found[("out of steps", "a turn used every request (maxSteps)")]["count"], 1)
        failed = [w for (k, w) in found if k == "tool failed"]
        self.assertEqual(failed, ["shot: shot: the game did not start in 60 s"])
        said = [w for (k, w) in found if k == "said it can't"]
        self.assertEqual(len(said), 1)
        self.assertTrue(said[0].startswith("I can't open Blender"))

    def test_the_report_lists_missing_tools_first_with_examples(self):
        text = al.report(al.scan(al.chat_files(str(self.game))), examples=1)
        self.assertTrue(text.startswith("## missing tool (2)"), text)
        self.assertIn("- blender: 2", text)
        self.assertIn("chat-20261219-1200.json #0: no tool 'blender'", text)
        self.assertLess(text.index("## refused"), text.index("## out of steps"))

    def test_no_conversations_is_an_error(self):
        self.assertEqual(al.main([self.dir.name + "/nowhere"]), 1)

    def test_json_output_has_every_line(self):
        self.assertEqual(al.main([str(self.game), "--json"]), 0)


if __name__ == "__main__":
    unittest.main()
