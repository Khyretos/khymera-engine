"""Tests for frames_worth_a_look.py (G531): verifier lines read, grouped into moments, the worst kept."""
import os
import tempfile
import unittest

import frames_worth_a_look as fw

LOG = """\
[12:00:01] [Player] motion verifier at 1.00 s (walk / state 0): footing foot_l heel into the ground 0.012 m past [frame 60, dt 0.0167 s, speed 1.20 m/s, up 0.00 m/s, feet 10, y 0.000]
[12:00:01] [Player] motion verifier at 1.02 s (walk / state 0): footing foot_l heel into the ground 0.031 m past, overlap hand_r in chest 0.02 m past [frame 61, dt 0.0167 s, speed 1.20 m/s, up 0.00 m/s, feet 10, y 0.000]
[12:00:02] [Player] motion verifier at 2.50 s (run / state 0): twitch hand_l 12 m/s^2 past [frame 150, dt 0.0167 s, speed 3.00 m/s, up 0.00 m/s, feet 01, y 0.000]
[12:00:03] [Player] motion verifier at 4.00 s (turn / state 0): crossed legs ankles 0.04 m past [frame 240, dt 0.0167 s, speed 1.00 m/s, up 0.00 m/s, feet 11, y 0.000]
[12:00:03] [Player] something else entirely
"""


class FramesWorthALook(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.log = os.path.join(self.dir, "run.log")
        with open(self.log, "w", encoding="utf-8") as fh:
            fh.write(LOG)

    def test_a_line_names_each_fault_with_its_kind_part_and_amount(self):
        t, context, frame, faults = fw.parse_line(LOG.splitlines()[1])
        self.assertAlmostEqual(t, 1.02)
        self.assertEqual(context, "walk / state 0")
        self.assertEqual(frame, 61)
        self.assertEqual(faults, [("footing", "foot_l heel into the ground", 0.031, "m"), ("overlap", "hand_r in chest", 0.02, "m")])
        self.assertEqual(fw.parse_line(LOG.splitlines()[3])[3], [("crossed legs", "ankles", 0.04, "m")])
        self.assertIsNone(fw.parse_line("[Player] something else entirely"))

    def test_close_lines_are_one_moment_and_soft_kinds_are_left_out(self):
        rows = fw.read_log(self.log)
        self.assertEqual(len(rows), 4)
        hard = fw.moments(rows, gap=0.25)
        self.assertEqual(len(hard), 2, "1.00 and 1.02 s are one moment; the twitch is soft")
        self.assertEqual(hard[0]["lines"], 2)
        self.assertEqual(hard[0]["worst"]["frame"], 61)
        self.assertAlmostEqual(hard[0]["worst"]["amount"], 0.031)
        self.assertEqual(len(fw.moments(rows, gap=0.25, soft=True)), 3)

    def test_the_best_moments_are_kept_in_the_order_they_happened(self):
        groups = fw.moments(fw.read_log(self.log))
        one = fw.pick(groups, most=1)
        self.assertEqual(len(one), 1)
        self.assertAlmostEqual(one[0]["start"], 1.00, msg="two lines and two kinds beat one")
        both = fw.pick(groups, most=5)
        self.assertEqual([round(g["start"], 2) for g in both], [1.00, 4.00])

    def test_the_nearest_shot_is_copied_and_listed(self):
        shots = os.path.join(self.dir, "shots")
        os.makedirs(shots)
        for f in (58, 62, 240):
            with open(os.path.join(shots, f"{f:05d}.png"), "wb") as fh:
                fh.write(b"png" + bytes([f % 256]))
        out = os.path.join(self.dir, "out")
        self.assertEqual(fw.main([self.log, out, "--frames", shots, "--offset", "0"]), 0)
        index = open(os.path.join(out, "index.md"), encoding="utf-8").read()
        self.assertIn("2 kept", index)
        self.assertIn("footing foot_l heel into the ground 0.031 m past", index)
        self.assertEqual(sorted(n for n in os.listdir(out) if n.endswith(".png")), ["look-01-1.02s.png", "look-02-4.00s.png"])
        with open(os.path.join(out, "look-01-1.02s.png"), "rb") as fh:
            self.assertEqual(fh.read(), b"png" + bytes([62]), "frame 61 -> the shot of frame 62")

    def test_a_clean_run_says_so(self):
        clean = os.path.join(self.dir, "clean.log")
        with open(clean, "w", encoding="utf-8") as fh:
            fh.write(LOG.splitlines()[2] + "\n")
        out = os.path.join(self.dir, "clean")
        fw.main([clean, out, "--dry-run"])
        self.assertIn("Nothing to look at", open(os.path.join(out, "index.md"), encoding="utf-8").read())


if __name__ == "__main__":
    unittest.main()
