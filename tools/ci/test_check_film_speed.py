#!/usr/bin/env python3
"""Tests for check_film_speed.py (G652): python3 -W error tools/ci/test_check_film_speed.py"""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

TOOL = os.path.join(os.path.dirname(os.path.abspath(__file__)), "check_film_speed.py")


def log_text(pictures, every, fixed=True):
    head = "[2026-12-13 05:00:00.000][engine][TestHarness][Game][info]: "
    lines = [head + "fixed frame time 0.016667 s"] if fixed else []
    for i in range(1, pictures + 1):
        sec = i * every / 60.0
        stamp = f"2026-12-13 05:{int(sec // 60):02d}:{sec % 60:06.3f}"
        lines.append(f"[{stamp}][engine][TestHarness][Game][info]: frame {i * every}: screenshot /tmp/s/f{i * every}.png (640x360)")
    return "\n".join(lines) + "\n"


def run(args):
    r = subprocess.run([sys.executable, "-W", "error", TOOL] + args, capture_output=True, text=True, check=False)
    return r.returncode, r.stdout


class FilmSpeed(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp()
        self.log = os.path.join(self.dir, "run.log")

    def tearDown(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def write(self, text):
        with open(self.log, "w", encoding="utf-8") as f:
            f.write(text)

    def test_the_rate_comes_from_the_log(self):
        self.write(log_text(60, 4))  # 15 pictures a game second
        code, out = run([self.log])
        self.assertEqual(code, 0, out)
        self.assertIn("-framerate 15", out)
        self.write(log_text(60, 4, fixed=False))  # the log's clock: the same
        self.assertIn("-framerate 15", run([self.log])[1])

    def test_a_log_without_pictures_fails(self):
        self.write("[2026-12-13 05:00:00.000][engine][TestHarness][Game][info]: fixed frame time 0.016667 s\n")
        self.assertEqual(run([self.log])[0], 1)

    @unittest.skipUnless(shutil.which("ffmpeg") and shutil.which("ffprobe"), "ffmpeg and ffprobe make and read the films")
    def test_a_15_fps_capture_passes_at_15_and_fails_at_60(self):
        self.write(log_text(60, 4))  # 4 game seconds
        for rate, want in ((15, 0), (60, 1)):
            film = os.path.join(self.dir, f"film{rate}.mp4")
            subprocess.run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", "color=c=gray:s=64x64", "-frames:v", "60", "-r", str(rate),
                            "-pix_fmt", "yuv420p", film], check=True)
            code, out = run([self.log, film])
            self.assertEqual(code, want, out)
            if want:
                self.assertIn("4.00x as fast", out)


if __name__ == "__main__":
    unittest.main()
