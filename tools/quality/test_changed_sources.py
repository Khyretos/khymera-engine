#!/usr/bin/env python3
"""changed_sources.py picks every changed .cpp, and one .cpp that shows each changed header."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from changed_sources import select  # noqa: E402

TEXTS = {
    "engine/include/khy/A.h": "",
    "engine/include/khy/B.h": '#include "khy/A.h"\n',
    "engine/include/khy/Alone.h": "",
    "engine/src/A.cpp": '#include "khy/A.h"\n',
    "engine/src/AAA.cpp": '#include <khy/A.h>\n',
    "engine/src/B.cpp": '  #  include "khy/B.h"\n',
    "tests/test_c.cpp": "int c;\n",
}


class Select(unittest.TestCase):
    def test_a_changed_cpp_counts_itself_and_other_files_do_not(self):
        self.assertEqual(select({"tests/test_c.cpp", "docs/README.md", "engine/src/Gone.cpp"}, TEXTS), ["tests/test_c.cpp"])

    def test_a_header_is_seen_from_the_cpp_of_its_own_name(self):
        self.assertEqual(select({"engine/include/khy/A.h"}, TEXTS), ["engine/src/A.cpp"])

    def test_a_changed_cpp_that_includes_the_header_is_enough(self):
        self.assertEqual(select({"engine/include/khy/A.h", "engine/src/AAA.cpp"}, TEXTS), ["engine/src/AAA.cpp"])

    def test_a_header_only_other_headers_include_is_seen_through_them(self):
        texts = {k: v for k, v in TEXTS.items() if k not in ("engine/src/A.cpp", "engine/src/AAA.cpp")}
        self.assertEqual(select({"engine/include/khy/A.h"}, texts), ["engine/src/B.cpp"])

    def test_a_header_nobody_includes_stops_nothing(self):
        self.assertEqual(select({"engine/include/khy/Alone.h"}, TEXTS), [])

    def test_other_rules_mean_every_file(self):
        self.assertEqual(len(select({".clang-tidy"}, TEXTS)), 4)


if __name__ == "__main__":
    unittest.main()
