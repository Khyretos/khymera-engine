import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_fixed_input as c  # noqa: E402


class FixedInputCheck(unittest.TestCase):
    def test_flags_a_press_in_fixed_update(self):
        src = 'void M::fixedUpdate(const Ctx& ctx) {\n    if (in.pressed("jump")) go();\n}\n'
        self.assertEqual(len(c.check_text(src, "m.cpp")), 1)

    def test_update_and_held_are_fine(self):
        src = ('void M::update(const Ctx&) { if (in.pressed("jump")) go(); }\n'
               'void M::fixedUpdate(const Ctx&) {\n    if (in.held("fire")) shoot();\n    if (in.pressedInTick("jump")) go();\n}\n')
        self.assertEqual(c.check_text(src, "m.cpp"), [])

    def test_comments_strings_and_the_marker_are_skipped(self):
        src = ('void fixedUpdate(const Ctx&) override {\n    // in.pressed("x")\n    log("pressed(");\n'
               '    if (in.released("y")) x(); // fixed-ok: read once per tick on purpose\n}\n')
        self.assertEqual(c.check_text(src, "m.h"), [])

    def test_the_tree_is_clean(self):
        self.assertEqual(c.main(["check_fixed_input.py"]), 0)


if __name__ == "__main__":
    unittest.main()
