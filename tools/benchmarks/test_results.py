#!/usr/bin/env python3
"""Tests for results.py (task 151): it reads a game's own report (khy-benchmark-game/1, written by
KHY_BENCHMARK=<s> ./games/<game>) as well as khy_benchmark's suite files (khy-benchmark/1).

    python3 -W error tools/benchmarks/test_results.py
"""

import json
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
RESULTS = os.path.join(HERE, "results.py")
GAME = os.path.join(HERE, "testdata", "khy-benchmark-game-sample.json")


def run(*args):
    return subprocess.run([sys.executable, "-W", "error", RESULTS, *args], capture_output=True, text=True, check=False)


class GameReport(unittest.TestCase):
    def test_hitches_lists_every_hitch_of_a_game_report(self):
        r = run("--hitches", GAME)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("town-night: 2 hitch(es)", r.stdout)
        self.assertIn("19.4 ms (median 16.7)", r.stdout)
        self.assertIn("top calls: Models renderShadow 5.1", r.stdout)
        self.assertIn("event: sky: night reflection map swapped", r.stdout)
        self.assertIn("1 more not listed", r.stdout)

    def test_one_file_shows_the_game_as_a_row(self):
        r = run(GAME)
        self.assertEqual(r.returncode, 0, r.stderr)
        row = next(line for line in r.stdout.splitlines() if line.startswith("town-night"))
        self.assertIn("60.0", row)
        self.assertIn("Models 5.20 ms", row)

    def test_a_game_report_compares_with_itself(self):
        r = run(GAME, GAME)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("60/52/3 (+0%/+0%)", r.stdout)

    def test_the_suite_format_still_reads(self):
        with open(GAME, encoding="utf-8") as f:
            report = json.load(f)
        suite = {"format": "khy-benchmark/1", "system": report["system"],
                 "demos": [{"id": "crowd", "status": "ok", "report": report,
                            "log": {"errors": 0, "warnings": 0, "messages": []}}]}
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "khy-benchmark-x.json")
            with open(path, "w", encoding="utf-8") as f:
                json.dump(suite, f)
            r = run("--hitches", path)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("crowd: 2 hitch(es)", r.stdout)

    def test_other_files_are_refused(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "x.json")
            with open(path, "w", encoding="utf-8") as f:
                json.dump({"format": "khy.scene"}, f)
            r = run(path)
        self.assertNotEqual(r.returncode, 0)
        self.assertIn("not a khy_benchmark results file", r.stderr)


if __name__ == "__main__":
    unittest.main()
