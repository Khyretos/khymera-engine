"""Tests for lua_to_data.py (a script's table of plain values as a data file)."""

import unittest

import lua_to_data as L

SCRIPT = '''local B = {}
B.base = 800 / (0.57 * 6.0)
-- the shop's tools
B.tools = {
  -- the first one
  { id = "claw", price = 10, speed = 6.0, -- a trailing note
    spot = Vec(1, -2, 0.5), clip = { "a", "b" }, ["two words"] = true, gone = nil },
  { id = "sledge", price = 150 }, -- the big one
}
B.bad = { f = function() end }
'''


@unittest.skipIf(L.ast is None, "luaparser is not installed (pip install luaparser)")
class LuaToData(unittest.TestCase):
    def test_plain_values_become_data(self):
        tools = L.convert(SCRIPT, "B.tools")
        self.assertEqual(len(tools), 2)
        claw = tools[0]
        self.assertEqual(claw["id"], "claw")
        self.assertIsInstance(claw["price"], int)
        self.assertIsInstance(claw["speed"], float, "6.0 stays a decimal number")
        self.assertEqual(claw["spot"], {"x": 1, "y": -2, "z": 0.5})
        self.assertEqual(claw["clip"], ["a", "b"])
        self.assertIs(claw["two words"], True)
        self.assertNotIn("gone", claw, "nil is no value")

    def test_comments_become_notes(self):
        tools = L.convert(SCRIPT, "B.tools")
        self.assertEqual(tools[0]["//"], "the first one")
        self.assertEqual(tools[0]["// speed"], "a trailing note", "a comment after a line is its last value's")
        self.assertEqual(tools[1]["//"], "the big one")
        self.assertEqual(L.convert(SCRIPT, "B.tools", notes=False)[0].get("//"), None)

    def test_sums_are_worked_out(self):
        self.assertAlmostEqual(L.convert(SCRIPT, "B.base"), 800 / (0.57 * 6.0))

    def test_code_is_not_data(self):
        with self.assertRaises(L.NotData):
            L.convert(SCRIPT, "B.bad")
        with self.assertRaises(L.NotData):
            L.convert(SCRIPT, "B.nothing")

    def test_check_leaves_notes_out_and_sees_changes(self):
        tools = L.convert(SCRIPT, "B.tools")
        same = L.strip_notes(tools)
        same[0]["speed"] = 6
        self.assertEqual(L.differences(tools, same), [], "notes and 6 vs 6.0 are no difference")
        same[1]["price"] = 151
        self.assertEqual(L.differences(tools, same), ["/1/price: 150 in the script, 151 in the data file"])

    def test_written_as_the_engine_writes(self):
        self.assertEqual(L.dumps({"b": 1, "a": [1.5]}), '{\n  "a": [\n    1.5\n  ],\n  "b": 1\n}\n')


if __name__ == "__main__":
    unittest.main()
