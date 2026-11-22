#!/usr/bin/env python3
"""check_layer.py tells a library include from an engine one."""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_layer  # noqa: E402


def libs_of(line):
    m = check_layer.INCLUDE.match(line)
    if not m:
        return []
    return sorted(lib for lib, pat in check_layer.LIBS.items() if pat.search(m.group(1)))


class CheckLayer(unittest.TestCase):
    def test_third_party_includes_are_found(self):
        self.assertEqual(libs_of("#include <SDL3/SDL.h>"), ["sdl"])
        self.assertEqual(libs_of('#include "SDL3/SDL_events.h"'), ["sdl"])
        self.assertEqual(libs_of("#include <RmlUi/Core/Context.h>"), ["rmlui"])
        self.assertEqual(libs_of("#include <JPH/Jolt.h>"), ["jolt"])
        self.assertEqual(libs_of("#include <imgui.h>"), ["imgui"])
        self.assertEqual(libs_of("#include <volk.h>"), ["vulkan"])

    def test_the_engines_own_headers_and_glm_are_fine(self):
        self.assertEqual(libs_of('#include "kke/Module.h"'), [])
        self.assertEqual(libs_of("#include <glm/glm.hpp>"), [])
        self.assertEqual(libs_of("#include <vector>"), [])

    def test_imgui_stays_in_its_backend(self):
        self.assertIn("engine/src/backends/imgui/", check_layer.PINS["imgui"])
        self.assertEqual(check_layer.pinned(), [])

    def test_the_allowlist_matches_the_tree(self):
        self.assertEqual(check_layer.main([]), 0)


if __name__ == "__main__":
    unittest.main()
