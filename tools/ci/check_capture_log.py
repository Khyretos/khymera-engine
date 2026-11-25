#!/usr/bin/env python3
"""Fails (exit 1) when a capture's run log says stand-in poses or missing assets were used (task 46c).

    tools/ci/check_capture_log.py LOG [LOG ...]

A video or screenshot made while an asset was missing shows hand-made stand-in poses or blocks, and judging a look from
it costs trust (docs/lessons/testing/no-stand-in-poses-in-videos.md). The capture scripts (tools/anim_weight/record*.sh)
call this on every log they write and exit non-zero on a hit; so does anyone who makes a capture by hand.
Lines it looks for: "ASSET WARNING" (kke::assetwarn, which the demo also shows on screen), "stand-in pose",
"missing asset", "not found (assets/" and ".fbx not found" (the games' missing-animation wording). A log with none of them is clean;
a log that is missing or empty fails too, since nothing says the run happened.
"""
import re
import sys

PATTERNS = [
    re.compile(r"ASSET WARNING"),
    re.compile(r"stand-in poses?", re.I),
    re.compile(r"missing[ -]asset", re.I),
    re.compile(r"not found \(assets/"),
    re.compile(r"\.fbx not found"),
]


def check(path):
    """The offending lines of one log (empty: clean), or None when the log cannot be read or is empty."""
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            lines = f.read().splitlines()
    except OSError:
        return None
    if not any(line.strip() for line in lines):
        return None
    return [line.strip() for line in lines if any(p.search(line) for p in PATTERNS)]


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
            print(f"{path}: {len(hits)} stand-in or missing-asset line(s); do not send this capture, fix the assets and record again:")
            for line in hits[:5]:
                print(f"  {line[:200]}")
            if len(hits) > 5:
                print(f"  ... and {len(hits) - 5} more")
        else:
            print(f"{path}: clean (no stand-in poses, no missing assets)")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
