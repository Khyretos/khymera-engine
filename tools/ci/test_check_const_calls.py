#!/usr/bin/env python3
"""Tests for check_const_calls.py: python3 tools/ci/test_check_const_calls.py"""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_const_calls as c  # noqa: E402

IK = """
namespace khy {
class CharacterIk {
public:
    struct Settings { bool on = false; };
    Settings& settings() { return m_s; }
    SETTINGS_CONST
    static int count();
    float weight() const;
private:
    Settings m_s;
};
} // namespace khy
"""

BODY_H = """
#include "khy/CharacterIk.h"
#include <memory>
class Helper { public: void poke(); };
class PlayerBody {
public:
    void logStats() const;
    void reset();
    int frames() const { return m_frames; }
    struct Held;
private:
    khy::CharacterIk m_ik;
    khy::CharacterIk* m_ikPtr = nullptr;
    std::unique_ptr<khy::CharacterIk> m_owned;
    mutable khy::CharacterIk m_cache;
    Helper& m_helper;
    float m_gain[size_t(4)] = {};
    int m_frames = 0;
};
"""

BODY_CPP = """
#include "PlayerBody.h"
struct PlayerBody::Held { int model = 0; };
void PlayerBody::logStats() const {
    // m_ik.settings() in a comment is no call
    const char* text = "m_ik.settings()";
    LINE
}
void PlayerBody::reset() { m_ik.settings().on = false; }
"""


def run(line, settings_const=False):
    with tempfile.TemporaryDirectory() as root:
        os.makedirs(os.path.join(root, "engine", "include", "khy"))
        os.makedirs(os.path.join(root, "games", "g"))
        with open(os.path.join(root, "engine", "include", "khy", "CharacterIk.h"), "w") as f:
            f.write(IK.replace("SETTINGS_CONST", "const Settings& settings() const { return m_s; }" if settings_const else ""))
        with open(os.path.join(root, "games", "g", "PlayerBody.h"), "w") as f:
            f.write(BODY_H)
        with open(os.path.join(root, "games", "g", "PlayerBody.cpp"), "w") as f:
            f.write(BODY_CPP.replace("LINE", line))
        return [(os.path.basename(p), n, m) for (p, n, m) in c.check(root)]


class ConstCalls(unittest.TestCase):
    def test_the_g409_break_is_found(self):
        # HARD's G409 r1: a const logStats() calling CharacterIk::settings(), which had no const version.
        found = run('bool on = m_ik.settings().on;')
        self.assertEqual(len(found), 1, found)
        self.assertEqual(found[0][:2], ("PlayerBody.cpp", 7))
        self.assertIn("m_ik.settings()", found[0][2])

    def test_a_const_overload_makes_it_fine(self):
        self.assertEqual(run('bool on = m_ik.settings().on;', settings_const=True), [])

    def test_const_and_static_callees_are_fine(self):
        self.assertEqual(run('float w = m_ik.weight(); int n = m_ik.count(); int f = frames();'), [])

    def test_pointers_references_mutable_and_smart_pointers_are_fine(self):
        # constness doesn't reach through a pointer or a reference member; mutable is meant for it.
        self.assertEqual(run('m_ikPtr->settings(); m_owned->settings(); m_cache.settings(); m_helper.poke();'), [])

    def test_a_non_const_member_function_of_its_own_is_found(self):
        found = run('if (m_frames) reset();')
        self.assertEqual(len(found), 1, found)
        self.assertIn("reset()", found[0][2])
        self.assertEqual(len(run('this->reset();')), 1)

    def test_calls_in_non_const_functions_and_text_are_left_alone(self):
        self.assertEqual(run('int x = 0; (void)x;'), [])

    def test_the_tree_has_none(self):
        # The engine as merged builds, so every call it flags there is a false alarm.
        root = os.path.realpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
        self.assertEqual(c.check(root), [])


if __name__ == "__main__":
    unittest.main()
