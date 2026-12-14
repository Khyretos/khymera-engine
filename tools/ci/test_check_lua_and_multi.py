#!/usr/bin/env python3
"""Tests for check_lua_and_multi.py: python3 tools/ci/test_check_lua_and_multi.py"""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_lua_and_multi as c  # noqa: E402


def hits(text):
    with tempfile.NamedTemporaryFile("w", suffix=".lua", delete=False) as f:
        f.write(text)
    try:
        return c.scan(f.name)
    finally:
        os.unlink(f.name)


class AndMulti(unittest.TestCase):
    def test_local_and_call_is_found_with_the_fix(self):
        h = hits('local id, why = models and models.load("a.glb")\n')
        self.assertEqual(len(h), 1)
        no, names, rhs, decl, test, call = h[0]
        self.assertEqual((no, names, decl, test), (1, ["id", "why"], "local id, why", "models"))
        self.assertEqual(call, 'models.load("a.glb")')

    def test_set_and_method_call_and_or(self):
        self.assertEqual(len(hits("a, b = ok and obj:get(1)\nx, y = cache[k] or make(k)\n")), 2)

    def test_fine_forms_pass(self):
        fine = ("local a, b = f(x)\n"                       # plain call keeps both
                "local a = f and f(x)\n"                     # one name
                "local a, b = (f and 1), g(x)\n"              # two values
                "local a, b = f and f(x), 2\n"                # top-level comma
                "local a, b = f and (g(x))\n"                 # wait: ends in call, see below
                "if a == b and f(x) then end\n"
                'local a, b = s, "and f(x)"\n'
                "local a, b = 1 -- and f(x)\n")
        found = [h[0] for h in hits(fine)]
        self.assertEqual(found, [5])  # (g(x)) is still one value through and: reported too

    def test_main_reports_and_exit_codes(self):
        d = tempfile.mkdtemp()
        p = os.path.join(d, "a.lua")
        with open(p, "w") as f:
            f.write("local a, b = f and f(1)\n")
        self.assertEqual(c.main([p]), 1)
        with open(p, "w") as f:
            f.write("local a, b\nif f then a, b = f(1) end\n")
        self.assertEqual(c.main([p]), 0)
        self.assertEqual(c.main([os.path.join(d, "missing")]), 2)
        os.unlink(p)
        os.rmdir(d)


if __name__ == "__main__":
    unittest.main()
