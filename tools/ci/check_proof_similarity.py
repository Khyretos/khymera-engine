#!/usr/bin/env python3
"""Refuse a before/after proof pair that is more than 90% the same (G656).

    check_proof_similarity.py BEFORE AFTER [--limit 0.90] [--region x,y,w,h] [--samples 12]

BEFORE and AFTER are two shots (png/jpg) or two films (mp4/webm/...). Films are
compared at the same share of their length (12 points by default), so a film
encoded at another speed still lines up by moment. Every picture is scaled to
160x90 grey; a pixel counts as "the same" when it differs by at most 6 of 255
levels. The pair's similarity is the share of same pixels over every compared
picture.

More than --limit (0.90) the same means the change can't be seen in the proof:
it prints REFUSED and exits 1. When the fix is a small part of the picture,
--region x,y,w,h (shares 0..1 of width/height) compares only that part, and the
report names the region so a reader knows the proof was cropped.

Needs ffmpeg and ffprobe. Exit 0 = the pair differs enough, 1 = refused,
2 = bad input.
"""
import argparse
import subprocess
import sys

WIDTH, HEIGHT = 160, 90
SAME_LEVELS = 6
STILL = {".png", ".jpg", ".jpeg", ".bmp", ".webp", ".ppm", ".tga"}


def is_still(path):
    lower = path.lower()
    return any(lower.endswith(ext) for ext in STILL)


def duration(path):
    out = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration",
                          "-of", "default=nw=1:nk=1", path], capture_output=True, text=True)
    try:
        return float(out.stdout.strip())
    except ValueError:
        raise SystemExit(f"{path}: ffprobe can't read its length ({out.stderr.strip()})")


def grey(path, at=None):
    """One picture of PATH (at AT seconds for a film) as WIDTH*HEIGHT grey bytes."""
    cmd = ["ffmpeg", "-v", "error"]
    if at is not None:
        cmd += ["-ss", f"{at:.3f}"]
    cmd += ["-i", path, "-frames:v", "1", "-vf", f"scale={WIDTH}:{HEIGHT}:flags=area,format=gray",
            "-f", "rawvideo", "-"]
    out = subprocess.run(cmd, capture_output=True)
    if out.returncode != 0 or len(out.stdout) < WIDTH * HEIGHT:
        raise SystemExit(f"{path}: ffmpeg gave no picture{'' if at is None else f' at {at:.2f} s'}"
                         f" ({out.stderr.decode(errors='replace').strip()})")
    return out.stdout[:WIDTH * HEIGHT]


def region_pixels(region):
    x, y, w, h = region
    x0, y0 = int(x * WIDTH), int(y * HEIGHT)
    x1, y1 = max(x0 + 1, int((x + w) * WIDTH)), max(y0 + 1, int((y + h) * HEIGHT))
    return [r * WIDTH + c for r in range(y0, min(y1, HEIGHT)) for c in range(x0, min(x1, WIDTH))]


def same_share(a, b, pixels):
    same = sum(1 for i in pixels if abs(a[i] - b[i]) <= SAME_LEVELS)
    return same / len(pixels)


def pictures(path, samples):
    if is_still(path):
        return [grey(path)]
    length = duration(path)
    # Stay off the very last moment, where a film may have no picture left.
    return [grey(path, length * (k + 0.5) / samples) for k in range(samples)]


def compare(before, after, region=None, samples=12):
    """Return (overall share the same, per-picture shares)."""
    a, b = pictures(before, samples), pictures(after, samples)
    if len(a) != len(b):
        raise SystemExit("compare a shot with a shot and a film with a film")
    pixels = region_pixels(region) if region else range(WIDTH * HEIGHT)
    shares = [same_share(x, y, pixels) for x, y in zip(a, b)]
    return sum(shares) / len(shares), shares


def parse_region(text):
    parts = [float(p) for p in text.split(",")]
    if len(parts) != 4 or any(p < 0 or p > 1 for p in parts) or parts[2] <= 0 or parts[3] <= 0:
        raise argparse.ArgumentTypeError("region is x,y,w,h as shares 0..1 of the picture")
    return tuple(parts)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("before")
    ap.add_argument("after")
    ap.add_argument("--limit", type=float, default=0.90)
    ap.add_argument("--region", type=parse_region)
    ap.add_argument("--samples", type=int, default=12)
    args = ap.parse_args(argv)
    try:
        overall, shares = compare(args.before, args.after, args.region, max(1, args.samples))
    except SystemExit as e:
        print(e, file=sys.stderr)
        return 2
    where = "" if not args.region else " in region " + ",".join(f"{v:g}" for v in args.region)
    if len(shares) > 1:
        print("per moment:", " ".join(f"{s * 100:.0f}%" for s in shares))
    print(f"{args.before} vs {args.after}: {overall * 100:.1f}% the same{where}")
    if overall > args.limit:
        print(f"REFUSED: more than {args.limit * 100:.0f}% the same; the change can't be seen. "
              "Film a scene where it shows, or give --region for the part that changed.")
        return 1
    print(f"OK: differs enough (limit {args.limit * 100:.0f}% the same)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
