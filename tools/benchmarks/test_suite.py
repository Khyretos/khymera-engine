#!/usr/bin/env python3
"""Checks the benchmark suites (task 15i): every demo whose own script ends says how, and none ends before its window does.

    python3 -W error tools/benchmarks/test_suite.py

A demo measured for `seconds` after `warmup` must still be playing at the end of the window; one whose order script
finished early measures an idle scene. An entry says `plays: loop` (the script starts again), `plays: <N>` (game
seconds before it ends, at least `seconds`) or `plays: ends` (measured to its own end; `seconds` is only a cap).
"""
import os
import unittest

import yaml

HERE = os.path.dirname(os.path.abspath(__file__))
SUITES = ["suite.yaml", "profile_suite.yaml"]
# Demos known to end by themselves (their own env switch plays a script and closes the window): each must say how.
SCRIPTED = ["pet_companion", "platoon", "showcase_stress", "cloth_tour", "walk_demo", "worlds_demo", "voxel_demo"]
# (voxel_demo and worlds_demo are only in suite.yaml; the test skips an id a suite does not have)


def load(name):
    with open(os.path.join(HERE, name), encoding="utf-8") as f:
        return yaml.safe_load(f)


class Suites(unittest.TestCase):
    def test_every_entry_outlasts_its_window(self):
        for name in SUITES:
            doc = load(name)
            defaults = doc.get("defaults", {})
            for d in doc["demos"]:
                with self.subTest(suite=name, demo=d["id"]):
                    seconds = float(d.get("seconds", defaults.get("seconds", 20)))
                    plays = d.get("plays")
                    if plays is None or plays in ("loop", "ends"):
                        continue
                    self.assertIsInstance(plays, (int, float), f"plays must be loop, ends or a number, not {plays!r}")
                    self.assertGreaterEqual(plays, seconds, f"the script ends after {plays} s, before the {seconds} s window does")

    def test_scripted_demos_say_how_they_run_on(self):
        for name in SUITES:
            ids = {d["id"]: d for d in load(name)["demos"]}
            for demo in SCRIPTED:
                if demo in ids:
                    with self.subTest(suite=name, demo=demo):
                        self.assertIn("plays", ids[demo], "a script that ends needs plays: loop, a length or ends")

    def test_loop_switches_are_set(self):
        for name in SUITES:
            ids = {d["id"]: d for d in load(name)["demos"]}
            self.assertEqual(ids["pet_companion"]["env"].get("KKE_PET_DEMO_LOOP"), "1")
            self.assertEqual(ids["platoon"]["env"].get("KKE_PLATOON_DEMO_LOOP"), "1")


if __name__ == "__main__":
    unittest.main()
