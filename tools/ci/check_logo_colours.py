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

Take the shot while the logo stands still and with no fade over it: on the load screen the engine's logo is in by
1.15 s but Kreative Kompas's signature fades in until 2.4 s (LogoIntro::draw), so hold it (KHY_LOAD_SCREEN_HOLD=4) and
shoot after 3 s. A colour that is missing but shows evenly dimmed toward the backdrop (all of the logo's colours by the
same share, as a fade or a veil does) is named with that share: "drawn at 96% (still fading in, or a veil)". BUILD
a06b61f67: the signature at 95.7%, white #F5F5F5, so the shot was taken before its fade ended; its colours were right. Needs ffmpeg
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


def backdrop_of(counts):
    """The commonest dark grey: what a fading logo is mixed toward."""
    dark = [(c, p) for p, c in counts.items() if max(p) < 48 and max(p) - min(p) <= 6]
    return max(dark)[1] if dark else (0, 0, 0)


def dimmed(counts, want, tolerance, least, backdrop):
    """The share (0.5..0.995) at which want mixed toward the backdrop shows on at least `least` pixels, or None: a logo
    in its right colours under a fade or a veil."""
    found = []
    for step in range(995, 499, -1):
        a = step / 1000.0
        mixed = tuple(want[k] * a + backdrop[k] * (1.0 - a) for k in range(3))
        n = sum(c for p, c in counts.items() if max(abs(p[k] - mixed[k]) for k in range(3)) <= tolerance)
        if n >= least:
            found.append((n, a))
    if not found:
        return None
    # The tolerance lets a run of shares match the same pixels: the middle of the run that matches the most.
    most = max(n for n, _ in found)
    shares = [a for n, a in found if n == most]
    return (min(shares) + max(shares)) / 2.0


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
        counts = None
        for name, want, n, nearest in check(pixels, colours, a.tolerance, a.least):
            w = "#%02X%02X%02X" % want
            if n >= a.least:
                print(f"PASS  {shot}: {name} {w}: {n} pixels within {a.tolerance}")
            else:
                bad += 1
                hint = f"; the shot has #{nearest[0]:02X}{nearest[1]:02X}{nearest[2]:02X} instead" if nearest else ""
                if counts is None:
                    counts = {}
                    for i in range(0, len(pixels), 3):
                        q = (pixels[i], pixels[i + 1], pixels[i + 2])
                        counts[q] = counts.get(q, 0) + 1
                share = dimmed(counts, want, a.tolerance, a.least, backdrop_of(counts))
                if share is not None:
                    hint = (f"; it is there drawn at {share * 100:.1f}% over the backdrop (still fading in, or a veil): "
                            "the colour is right, take the shot after the fade")
                print(f"FAIL  {shot}: {name} {w}: {n} pixels within {a.tolerance} (need {a.least}){hint}")
    print("check_logo_colours: " + ("OK" if not bad else f"{bad} colour(s) missing: a tint, a gamma or a veil over the logo"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
