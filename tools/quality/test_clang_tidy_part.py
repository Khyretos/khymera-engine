#!/usr/bin/env python3
"""tools/quality/clang_tidy_part.py: every file is in exactly one part, and the headers count in any folder."""
import re
import unittest

import clang_tidy_part as tidy


class Parts(unittest.TestCase):
    def test_only_our_sources_once_each(self):
        entries = [{"file": f"/src/{f}"} for f in ("engine/src/B.cpp", "engine/src/A.cpp", "engine/src/A.cpp", "third_party/x/X.cpp",
                                                   "build/_deps/sdl/src/S.cpp", "engine/src/c.c", "tools/khy_cook/main.cpp")]
        self.assertEqual(tidy.sources(entries, "/src"), ["/src/engine/src/A.cpp", "/src/engine/src/B.cpp", "/src/tools/khy_cook/main.cpp"])

    def test_every_file_is_in_one_part(self):
        files = [f"f{i:02}" for i in range(20)]
        parts = [tidy.part_of(files, i, 3) for i in (1, 2, 3)]
        self.assertEqual(sorted(sum(parts, [])), files)
        self.assertLessEqual(max(map(len, parts)) - min(map(len, parts)), 1)

    def test_headers_the_build_makes(self):
        ninja = ("build gen/a_permutations.h gen/a.spv | ${cmake_ninja_workdir}gen/a_permutations.h: CUSTOM_COMMAND x.glsl || y\n"
                 "build engine/generated/LuaCheckFiles.cpp: CUSTOM_COMMAND x.lua\nbuild bin/runtime/game.lua: CUSTOM_COMMAND game.lua\nbuild engine/a.cpp.o: CXX_COMPILER a.cpp\n")
        self.assertEqual(tidy.generated(ninja), ["gen/a_permutations.h"])

    def test_headers_count_in_a_folder_with_any_name(self):
        for root in ("/src", "/work/khymera-engine", "/tmp/a+b"):
            whole = re.escape(root) + "/" + tidy.OURS + ".*"
            self.assertTrue(re.match(whole, f"{root}/engine/include/khy/Index.h"))
            self.assertFalse(re.match(whole, f"{root}/build/_deps/sdl/SDL.h"))


if __name__ == "__main__":
    unittest.main()
