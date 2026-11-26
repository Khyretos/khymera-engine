#!/usr/bin/env python3
"""Tests for tools/gen/dungeon_walker.py: the route it plans on a small hand-made layout."""

import pathlib
import sys
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import dungeon_walker  # noqa: E402

# Entrance room, a corridor with a locked door (1), a key room on the side, the boss room behind the door.
ROWS = [
    "###########",
    "#S.,K,.1.B#",
    "###########",
]


def layout(door_key=True):
    cell = 5
    g = {"width": 11, "height": 3, "cell": cell, "rows": ROWS}

    def at(x, y):
        return [(x - 11 / 2 + 0.5) * cell, 0, (y - 3 / 2 + 0.5) * cell]

    markers = [{"kind": "boss", "pos": at(9, 1), "node": 2}]
    if door_key:
        markers.append({"kind": "key", "pos": at(4, 1), "level": 1, "node": 1})
    return {"grid": g, "spawn": {"pos": at(1, 1)}, "markers": markers,
            "colliders": [{"centre": at(7, 1), "half": [0.3, 1.5, 2.5], "gate": "door:1"}]}


class Plan(unittest.TestCase):
    def test_fetches_the_key_then_opens_the_door_and_ends_at_the_boss(self):
        route, goal = dungeon_walker.plan(layout())
        acts = [a for wp in route for a in wp[2]]
        self.assertEqual(acts, ["key:1", "open:door:1"])
        self.assertAlmostEqual(route[-1][0], goal[0], places=1)

    def test_a_locked_door_with_no_key_has_no_route(self):
        with self.assertRaises(SystemExit):
            dungeon_walker.plan(layout(door_key=False))


if __name__ == "__main__":
    unittest.main()
