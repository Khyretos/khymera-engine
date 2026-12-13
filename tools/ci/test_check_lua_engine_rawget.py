#!/usr/bin/env python3
"""check_lua_engine_rawget.py finds rawget(_G, "<engine table>") and leaves other rawgets alone (G689)."""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_lua_engine_rawget as c  # noqa: E402


class CheckLuaEngineRawget(unittest.TestCase):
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
                return c.problems({"console", "physics"})
            finally:
                c.ROOT = old

    def test_engine_tables_are_found(self):
        found = self.scan({"games/g/scripts/a.lua": 'local con = rawget(_G, "console")\n',
                           "demos/d/b.lua": "x = rawget( _ENV , 'physics' )\n"})
        self.assertEqual(len(found), 2, found)
        self.assertTrue(any(f.startswith("games/g/scripts/a.lua:1:") for f in found), found)

    def test_other_rawgets_comments_and_third_party_are_not(self):
        found = self.scan({"games/g/scripts/a.lua": 'local t = rawget(_G, "myGlobal")\nlocal v = rawget(t, "console")\n'
                                                    '-- rawget(_G, "console") in a comment\nlocal c = console\n',
                           "third_party/luacheck/x.lua": 'local jit = rawget(_G, "console")\n'})
        self.assertEqual(found, [])

    def test_the_repository_is_clean(self):
        self.assertEqual(c.problems(c.engine_tables()), [])


if __name__ == "__main__":
    unittest.main()
