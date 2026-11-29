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

    def test_jolt_is_pinned_to_its_backend_folder(self):
        self.assertEqual(check_layer.BACKEND_HOMES["jolt"], ["engine/src/backends/jolt/"])

    def test_audio_and_network_libraries_are_pinned_to_their_backend_folders(self):
        self.assertEqual(check_layer.BACKEND_HOMES["miniaudio"], ["engine/src/backends/miniaudio/"])
        self.assertEqual(check_layer.BACKEND_HOMES["enet"], ["engine/src/backends/enet/"])

    def test_every_other_library_is_pinned_to_the_files_that_use_it(self):
        for lib in ("openxr", "yaml", "tracy", "fsr", "bc7", "steamaudio", "meshopt", "cgltf", "ufbx",
                    "voicecodec", "monocypher", "spirvcross", "detour", "database"):
            self.assertIn(lib, check_layer.LIBS)
            self.assertTrue(check_layer.BACKEND_HOMES[lib], lib)
        self.assertTrue(check_layer.LIBS["detour"].search("DetourNavMesh.h"))
        self.assertFalse(check_layer.LIBS["detour"].search("khy/NavMesh.h"))

    def test_femfx_lives_only_in_its_backend_folder(self):
        self.assertEqual(check_layer.BACKENDS["femfx"]["folder"], "engine/src/backends/femfx/")
        self.assertTrue(check_layer.BACKENDS["femfx"]["names"].search("AMD::FmScene* s;"))
        self.assertFalse(check_layer.BACKENDS["femfx"]["names"].search("SoftScene* s;"))

    def test_the_engines_own_headers_and_glm_are_fine(self):
        self.assertEqual(libs_of('#include "khy/Module.h"'), [])
        self.assertEqual(libs_of("#include <glm/glm.hpp>"), [])
        self.assertEqual(libs_of("#include <vector>"), [])

    def test_rmlui_names_count_only_in_code(self):
        names = check_layer.BACKENDS["rmlui"]["names"]
        self.assertTrue(names.search(check_layer.code_part("Rml::Element* e = nullptr;")))
        self.assertTrue(names.search(check_layer.code_part("namespace Rml {")))
        self.assertFalse(names.search(check_layer.code_part("// Rml::Element is the library's")))
        self.assertFalse(names.search(check_layer.code_part('log("no Rml::Context yet");')))
        self.assertFalse(names.search(check_layer.code_part("khy::ui::Element e;")))

    def test_rmlui_lives_only_in_its_backend_folder(self):
        # Task 221: every RmlUi include and name is in engine/src/backends/rmlui/; this list stays empty.
        outside = sorted(path for path, libs in check_layer.scan().items() if "rmlui" in libs)
        self.assertEqual(outside, [])

    def test_imgui_stays_in_its_backend(self):
        self.assertIn("engine/src/backends/imgui/", check_layer.PINS["imgui"])
        self.assertEqual(check_layer.pinned(), [])

    def test_the_allowlist_matches_the_tree(self):
        self.assertEqual(check_layer.main([]), 0)


if __name__ == "__main__":
    unittest.main()
