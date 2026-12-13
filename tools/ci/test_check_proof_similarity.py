#!/usr/bin/env python3
"""Tests for check_proof_similarity.py (G656)."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_proof_similarity as sim  # noqa: E402

HAVE_FFMPEG = bool(shutil.which("ffmpeg") and shutil.which("ffprobe"))


def make(path, source, frames=None):
    cmd = ["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", source]
    if frames:
        cmd += ["-frames:v", str(frames), "-pix_fmt", "yuv420p"]
    else:
        cmd += ["-frames:v", "1"]
    subprocess.run(cmd + [path], check=True)


@unittest.skipUnless(HAVE_FFMPEG, "ffmpeg and ffprobe read the pictures")
class ProofSimilarity(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()

    def tearDown(self):
        shutil.rmtree(self.dir)

    def path(self, name):
        return os.path.join(self.dir, name)

    def test_the_same_shot_twice_is_refused(self):
        make(self.path("a.png"), "testsrc=s=320x180")
        shutil.copy(self.path("a.png"), self.path("b.png"))
        self.assertEqual(sim.main([self.path("a.png"), self.path("b.png")]), 1)

    def test_a_shot_that_changed_passes(self):
        make(self.path("a.png"), "testsrc=s=320x180")
        make(self.path("b.png"), "testsrc2=s=320x180")
        overall, _ = sim.compare(self.path("a.png"), self.path("b.png"))
        self.assertLess(overall, 0.9)
        self.assertEqual(sim.main([self.path("a.png"), self.path("b.png")]), 0)

    def test_a_small_change_is_refused_unless_its_region_is_named(self):
        make(self.path("a.png"), "color=c=gray:s=320x180")
        # A white square in the top left fifth: about 4% of the picture changes.
        make(self.path("b.png"), "color=c=gray:s=320x180,drawbox=x=0:y=0:w=64:h=36:c=white:t=fill")
        self.assertEqual(sim.main([self.path("a.png"), self.path("b.png")]), 1)
        self.assertEqual(sim.main([self.path("a.png"), self.path("b.png"), "--region", "0,0,0.2,0.2"]), 0)

    def test_films_are_compared_moment_by_moment(self):
        make(self.path("a.mp4"), "testsrc=s=320x180:r=30", frames=120)
        make(self.path("other.mp4"), "testsrc2=s=320x180:r=30", frames=120)
        self.assertEqual(sim.main([self.path("a.mp4"), self.path("other.mp4"), "--samples", "4"]), 0)
        same, _ = sim.compare(self.path("a.mp4"), self.path("a.mp4"), samples=4)
        self.assertGreater(same, 0.99)

    def test_a_shot_against_a_film_is_bad_input(self):
        make(self.path("a.png"), "testsrc=s=320x180")
        make(self.path("b.mp4"), "testsrc=s=320x180:r=30", frames=30)
        self.assertEqual(sim.main([self.path("a.png"), self.path("b.mp4")]), 2)


if __name__ == "__main__":
    unittest.main()
