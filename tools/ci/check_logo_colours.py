#!/usr/bin/env python3
"""Fail a screenshot whose logos are not in the brand kit's own colours.

    check_logo_colours.py SHOT [SHOT...] [--tolerance 2] [--least 40] [--colour NAME=#RRGGBB]...

Kees 14 Dec: "the loading screen is using a darker tint of the Kreative Kompas logo ... keep the original colour". The
cause was a 10-bit (UNORM) swapchain: the logo's shaders wrote linear colour there, so #F39420 showed as #E54C04
and #5C398E as #1B0A45. A shot of the loading screen, the intro or the main menu must hold each brand colour
below exactly, within --tolerance (2 of 255) per channel, on at least --least pixels: the flat insides of the logos are
drawn pixel for pixel, so a tint, a darker gamma or a dim veil leaves none. --colour adds or replaces one (the name
first, so a shot without the engine's own logo can check another).

    Kreative Kompas orange   #F39420   (the signature under the motto, assets/branding/kreative-kompas/logo.png)
    Kreative Kompas violet   #5C398E
    Ignition Orange          #F56E0A   (Khymera's eyes and triangle, assets/branding/generated/splash-logo.png)

Take the shot while the logo stands still (KHY_INTRO_FREEZE / the load screen) and with no fade over it. Needs ffmpeg
(reads png, jpg is not exact enough: use png). Exit 0 = every colour found, 1 = one missing (prints the nearest colour
the shot has instead), 2 = bad input.
"""
import argparse
import subprocess
import sys

BRAND = {
    "kompas-orange": (0xF3, 0x94, 0x20),
    "kompas-violet": (0x5C, 0x39, 0x8E),
    "ignition-orange": (0xF5, 0x6E, 0x0A),
}


def hex_colour(text):
    t = text.strip().lstrip("#")
    if len(t) != 6:
        raise ValueError(text)
    return tuple(int(t[i:i + 2], 16) for i in (0, 2, 4))


def read_rgb(path):
    """(width, height, bytes) of the picture as 8-bit RGB."""
    probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height",
                            "-of", "csv=p=0", path], capture_output=True, text=True)
    if probe.returncode != 0 or "," not in probe.stdout:
        raise RuntimeError(f"{path}: not a picture ffprobe reads")
    w, h = (int(v) for v in probe.stdout.strip().split(",")[:2])
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-frames:v", "1", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                         capture_output=True)
    if raw.returncode != 0 or len(raw.stdout) < w * h * 3:
        raise RuntimeError(f"{path}: ffmpeg could not read it")
    return w, h, raw.stdout[: w * h * 3]


def check(pixels, colours, tolerance, least):
    """[(name, wanted, count, nearest)] for every colour: count = pixels within tolerance, nearest = the closest colour
    the picture has (by the largest channel difference) when count is short."""
    counts = {}
    for i in range(0, len(pixels), 3):
        p = (pixels[i], pixels[i + 1], pixels[i + 2])
        counts[p] = counts.get(p, 0) + 1
    out = []
    for name, want in colours.items():
        n = sum(c for p, c in counts.items() if max(abs(p[k] - want[k]) for k in range(3)) <= tolerance)
        nearest = None
        if n < least:
            # The most common colour among those of the same kind (same strongest channel), as a hint of what drew instead.
            kin = [(c, p) for p, c in counts.items() if max(range(3), key=lambda k: p[k]) == max(range(3), key=lambda k: want[k])
                   and max(p) - min(p) > 40]
            if kin:
                nearest = max(kin)[1]
        out.append((name, want, n, nearest))
    return out


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("shots", nargs="+")
    ap.add_argument("--tolerance", type=int, default=2)
    ap.add_argument("--least", type=int, default=40)
    ap.add_argument("--colour", action="append", default=[], help="NAME=#RRGGBB")
    ap.add_argument("--only", action="store_true", help="check only the --colour ones, not the brand's three")
    a = ap.parse_args(argv)
    colours = {} if a.only else dict(BRAND)
    try:
        for c in a.colour:
            name, value = c.split("=", 1)
            colours[name] = hex_colour(value)
    except ValueError:
        print("check_logo_colours: --colour is NAME=#RRGGBB", file=sys.stderr)
        return 2
    bad = 0
    for shot in a.shots:
        try:
            _, _, pixels = read_rgb(shot)
        except RuntimeError as e:
            print(f"check_logo_colours: {e}", file=sys.stderr)
            return 2
        for name, want, n, nearest in check(pixels, colours, a.tolerance, a.least):
            w = "#%02X%02X%02X" % want
            if n >= a.least:
                print(f"PASS  {shot}: {name} {w}: {n} pixels within {a.tolerance}")
            else:
                bad += 1
                hint = f"; the shot has #{nearest[0]:02X}{nearest[1]:02X}{nearest[2]:02X} instead" if nearest else ""
                print(f"FAIL  {shot}: {name} {w}: {n} pixels within {a.tolerance} (need {a.least}){hint}")
    print("check_logo_colours: " + ("OK" if not bad else f"{bad} colour(s) missing: a tint, a gamma or a veil over the logo"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
