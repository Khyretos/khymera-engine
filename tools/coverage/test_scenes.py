#!/usr/bin/env python3
"""tools/coverage/scenes.txt lists programs that exist, with settings that read as VAR=value (task 57)."""

import os
import re
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import report  # noqa: E402

ROOT = report.ROOT


def cmake_text():
    text = []
    for dirpath, dirs, files in os.walk(ROOT):
        dirs[:] = [d for d in dirs if d not in (".git", "third_party", "build", "node_modules") and not d.startswith("build-")]
        if "CMakeLists.txt" in files:
            with open(os.path.join(dirpath, "CMakeLists.txt"), encoding="utf-8", errors="replace") as f:
                text.append(f.read())
    return "\n".join(text)


class Scenes(unittest.TestCase):
    def test_every_program_in_the_list_is_a_target(self):
        text = cmake_text()
        for demo, _env, _secs in report.read_scenes(os.path.join(ROOT, "tools", "coverage", "scenes.txt")):
            self.assertRegex(text, rf"(?<![A-Za-z0-9_]){demo}(?![A-Za-z0-9_])", f"{demo} is in no CMakeLists.txt")

    def test_a_line_reads_as_program_settings_and_seconds(self):
        with tempfile.NamedTemporaryFile("w", suffix=".txt", delete=False) as f:
            f.write("# a comment\n\nsandbox KKE_TAA=1 seconds=7  # trailing\nkke_demo\n")
        got = report.read_scenes(f.name)
        os.unlink(f.name)
        self.assertEqual(got, [("sandbox", {"KKE_TAA": "1"}, 7), ("kke_demo", {}, None)])

    def test_the_settings_named_exist_in_the_engine(self):
        src = ""
        for top in ("engine/src", "demos", "games"):
            for dirpath, _d, files in os.walk(os.path.join(ROOT, top)):
                for n in files:
                    if n.endswith((".cpp", ".h")):
                        with open(os.path.join(dirpath, n), encoding="utf-8", errors="replace") as fh:
                            src += fh.read()
        for _demo, env, _s in report.read_scenes(os.path.join(ROOT, "tools", "coverage", "scenes.txt")):
            for var in env:
                self.assertIn(f'"{var}"', src, f"{var} is not read anywhere")


if __name__ == "__main__":
    unittest.main()
