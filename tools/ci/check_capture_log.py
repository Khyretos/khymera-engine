#!/usr/bin/env python3
"""Fails (exit 1) when a capture's run log says stand-in poses or missing assets were used (task 46c).

    tools/ci/check_capture_log.py LOG [LOG ...]

A video or screenshot made while an asset was missing shows hand-made stand-in poses or blocks, and judging a look from
it costs trust (docs/lessons/testing/no-stand-in-poses-in-videos.md). The capture scripts (tools/anim_weight/record*.sh)
call this on every log they write and exit non-zero on a hit; so does anyone who makes a capture by hand.
Lines it looks for: "ASSET WARNING" (khy::assetwarn, which the demo also shows on screen), "stand-in pose",
"missing asset", "not found (assets/" and ".fbx not found" (the games' missing-animation wording), and (G653, Kees 13 Dec)
"not installed" and "asset catalog: 0" (a game run without its art packs). A log with none of them is clean; a log that is
missing or empty fails too, since nothing says the run happened.

G653: a capture of Kreative Destruction or Chaos Buddies must be of the program in play-games (play-destruction,
play-games/<game>), which has the paid art; the generic build's program (bin/games) has none. The engine logs
"program: <path>" at start; a KD or CB log whose program is not in a play folder, or that does not say, fails.
"""
import re
import sys

PATTERNS = [
    re.compile(r"ASSET WARNING"),
    re.compile(r"stand-in poses?", re.I),
    re.compile(r"missing[ -]asset", re.I),
    re.compile(r"not found \(assets/"),
    re.compile(r"\.fbx not found"),
    re.compile(r"not installed"),
    re.compile(r"asset catalog: 0\b"),
]
# The games whose captures must come from a play folder (their window titles, as every log line carries them).
ART_GAMES = ("Kreative Destruction", "Chaos Buddies")
PROGRAM = re.compile(r"\]: program: (.+)$")
PLAY_FOLDER = re.compile(r"[/\\](play-destruction|play-games)[/\\]")


def check(path):
    """The offending lines of one log (empty: clean), or None when the log cannot be read or is empty."""
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            lines = f.read().splitlines()
    except OSError:
        return None
    if not any(line.strip() for line in lines):
        return None
    hits = [line.strip() for line in lines if any(p.search(line) for p in PATTERNS)]
    game = next((g for g in ART_GAMES if any("[" + g + "]" in line for line in lines[:400])), None)
    if game:
        programs = [m.group(1).strip() for m in (PROGRAM.search(line) for line in lines) if m]
        if not programs:
            hits.append(f"{game}: the log does not say which program ran (no 'program:' line): not a play-games run")
        elif not PLAY_FOLDER.search(programs[0]):
            hits.append(f"{game}: the program {programs[0]} is not in play-games or play-destruction (no paid art there)")
    return hits


def main(argv):
    if not argv:
        print(__doc__.strip().splitlines()[0])
        return 2
    bad = False
    for path in argv:
        hits = check(path)
        if hits is None:
            print(f"{path}: no log to read (missing or empty): the run did not happen or did not log")
            bad = True
        elif hits:
            bad = True
            print(f"{path}: {len(hits)} stand-in, missing-asset or wrong-program line(s); do not send this capture, fix it and record again:")
            for line in hits[:5]:
                print(f"  {line[:200]}")
            if len(hits) > 5:
                print(f"  ... and {len(hits) - 5} more")
        else:
            print(f"{path}: clean (no stand-in poses, no missing assets)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
