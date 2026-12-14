#!/usr/bin/env python3
"""Tests for check_logo_colours.py: the brand colours pass, the darker 10-bit-swapchain ones (linear colour written to a
UNORM target, Kees 14 Dec) fail. Pictures are written as PNG by hand (zlib), read back through ffmpeg."""
import os
import shutil
import struct
import sys
import tempfile
import unittest
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_logo_colours as clc  # noqa: E402


def write_png(path, w, h, colour_at):
    rows = b"".join(b"\x00" + b"".join(bytes(colour_at(x, y)) for x in range(w)) for y in range(h))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                + chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


def srgb_to_linear_byte(c):
    v = c / 255.0
    v = v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    return round(v * 255)


def logo(colours):
    # Black Quimera with three 20 px bands, one a brand colour each.
    def at(x, y):
        return colours[y // 20] if y < 20 * len(colours) else (10, 10, 10)
    return at


@unittest.skipUnless(shutil.which("ffmpeg") and shutil.which("ffprobe"), "needs ffmpeg")
class LogoColours(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="logo_colours_")

    def tearDown(self):
        shutil.rmtree(self.dir, ignore_errors=True)

    def shot(self, name, colours):
        p = os.path.join(self.dir, name)
        write_png(p, 40, 80, logo(colours))
        return p

    def test_the_kit_colours_pass(self):
        p = self.shot("good.png", list(clc.BRAND.values()))
        self.assertEqual(clc.main([p, "--least", "100"]), 0)

    def test_a_logo_still_fading_in_says_so(self):
        # BUILD a06b61f67: the signature at about 95.7% over the #0A0A0A backdrop (#F39420 -> #E98F1E): still a FAIL,
        # but named as a fade, not a wrong colour.
        a = 0.957
        faded = [tuple(round(c * a + 10 * (1 - a)) for c in v) for v in clc.BRAND.values()]
        p = self.shot("fading.png", faded)
        import io
        from contextlib import redirect_stdout
        out = io.StringIO()
        with redirect_stdout(out):
            self.assertEqual(clc.main([p, "--least", "100"]), 1)
        self.assertIn("drawn at 95.", out.getvalue())
        self.assertIn("still fading in", out.getvalue())

    def test_a_wrong_colour_is_not_called_a_fade(self):
        p = self.shot("wrong.png", [(0xE5, 0x4C, 0x04), (0x1B, 0x0A, 0x45), (0xF5, 0x6E, 0x0A)])
        import io
        from contextlib import redirect_stdout
        out = io.StringIO()
        with redirect_stdout(out):
            self.assertEqual(clc.main([p, "--least", "100"]), 1)
        self.assertNotIn("fading", out.getvalue())

    def test_within_two_levels_passes(self):
        p = self.shot("near.png", [tuple(min(255, c + 2) for c in v) for v in clc.BRAND.values()])
        self.assertEqual(clc.main([p, "--least", "100"]), 0)

    def test_linear_colour_on_a_unorm_target_fails(self):
        darker = [tuple(srgb_to_linear_byte(c) for c in v) for v in clc.BRAND.values()]
        self.assertEqual(darker[0], (0xE5, 0x4C, 0x04))  # the darker orange: #E54C04
        p = self.shot("dark.png", darker)
        self.assertEqual(clc.main([p, "--least", "100"]), 1)

    def test_three_levels_off_fails(self):
        p = self.shot("off.png", [tuple(max(0, c - 3) for c in v) for v in clc.BRAND.values()])
        self.assertEqual(clc.main([p, "--least", "100"]), 1)


if __name__ == "__main__":
    unittest.main()
