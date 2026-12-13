#!/usr/bin/env python3
"""Fails (exit 1) when a film plays at another speed than the run it was made from (G652, Kees 13 Dec: a capture taken
at 15 pictures a game second was encoded at 60 and played 4x too fast).

    tools/ci/check_film_speed.py RUN_LOG [FILM]

RUN_LOG is the game's log of the capture run (KHY_SHOTS): its "frame N: screenshot ..." lines and, for a fixed-step
run (KHY_FIXED_DT), its "fixed frame time" line give how many game seconds the pictures cover and so the frame rate
the film must be encoded at; without a fixed step the log's clock times of the first and last picture are used.
With FILM (needs ffprobe) the film's length must be within 5% of that span. Without FILM it only prints the rate:
    ffmpeg -framerate <rate> -i shots/f%d.png ...   (use the rate it prints, never a guessed 30 or 60)
"""
import datetime
import json
import re
import subprocess
import sys

SHOT = re.compile(r"^\[([0-9-]+ [0-9:.]+)\].*\]: frame (\d+): screenshot ")
FIXED = re.compile(r"fixed frame time ([0-9.]+) s")
TOLERANCE = 0.05


def span(log_path):
    """(pictures, game seconds they cover, how it was measured), or None when the log has fewer than two pictures."""
    with open(log_path, encoding="utf-8", errors="replace") as f:
        lines = f.read().splitlines()
    dt = None
    shots = []
    for line in lines:
        m = FIXED.search(line)
        if m:
            dt = float(m.group(1))
        m = SHOT.search(line)
        if m:
            shots.append((int(m.group(2)), m.group(1)))
    if len(shots) < 2:
        return None
    shots.sort()
    first, last = shots[0], shots[-1]
    if dt:
        # Each picture stands for the frames up to the next: n pictures cover n gaps of their spacing.
        gap = (last[0] - first[0]) / (len(shots) - 1)
        return len(shots), len(shots) * gap * dt, f"fixed step {dt:.6f} s, a picture every {gap:g} frames"
    t0 = datetime.datetime.fromisoformat(first[1])
    t1 = datetime.datetime.fromisoformat(last[1])
    secs = (t1 - t0).total_seconds() * len(shots) / (len(shots) - 1)
    return len(shots), secs, "no fixed step: the log's clock between the first and the last picture"


def film_seconds(film):
    r = subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "json", film],
                       capture_output=True, text=True, check=False)
    if r.returncode != 0:
        return None
    try:
        return float(json.loads(r.stdout)["format"]["duration"])
    except (KeyError, ValueError):
        return None


def main(argv):
    if not argv or len(argv) > 2:
        print(__doc__.strip().splitlines()[0])
        return 2
    s = span(argv[0])
    if s is None:
        print(f"{argv[0]}: fewer than two screenshots in the log: nothing to time")
        return 1
    n, secs, how = s
    rate = n / secs if secs > 0 else 0.0
    print(f"{argv[0]}: {n} pictures over {secs:.2f} game seconds ({how}): encode at -framerate {rate:.4g}")
    if len(argv) == 1:
        return 0
    got = film_seconds(argv[1])
    if got is None:
        print(f"{argv[1]}: ffprobe could not read the film's length")
        return 1
    off = got / secs - 1.0 if secs > 0 else 1.0
    if abs(off) > TOLERANCE:
        speed = secs / got if got > 0 else float("inf")
        print(f"{argv[1]}: {got:.2f} s long, the run was {secs:.2f} s: it plays {speed:.2f}x as fast as the game ran. "
              f"REFUSED: encode again at -framerate {rate:.4g}")
        return 1
    print(f"{argv[1]}: {got:.2f} s long for a {secs:.2f} s run ({off * 100:+.1f}%): plays at the game's speed")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
