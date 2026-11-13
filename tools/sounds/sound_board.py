#!/usr/bin/env python3
"""Listen to the sound mapping without running a game (task 145).

    python3 tools/sounds/sound_board.py assets/sounds/sound_events.yaml OUT_DIR

Writes one file per group of events into OUT_DIR (impacts.flac,
footsteps.flac, breaks.flac, ui.flac, guns.flac, nature.flac,
ambience.flac, other.flac): every file of every event in the group, one
after the other with a short gap (ambience: the first 12 s of each), and
OUT_DIR/sound_board.txt saying which sound plays when. Needs ffmpeg.
"""

import os
import shutil
import subprocess
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ci"))
from check_sound_events import mapping_events  # noqa: E402  (same parser as the check)

GROUPS = [("impacts", ("impact",)), ("footsteps", ("footstep",)), ("breaks", ("break",)), ("ui", ("ui",)),
          ("guns", ("gun", "explosion")), ("nature", ("tree", "plant", "water", "cloth", "thunder")), ("ambience", ("ambience",))]
GAP = 0.6
AMBIENCE_SECONDS = 12.0


def group_of(event):
    head = event.split(".")[0]
    for name, heads in GROUPS:
        if head in heads:
            return name
    return "other"


def seconds(ffprobe, path):
    r = subprocess.run([ffprobe, "-v", "error", "-show_entries", "format=duration", "-of", "default=nw=1:nk=1", path],
                       capture_output=True, text=True, check=False)
    try:
        return float(r.stdout.strip())
    except ValueError:
        return 0.0


def main():
    if len(sys.argv) != 3:
        print(__doc__)
        return 2
    mapping, out = sys.argv[1], sys.argv[2]
    ffmpeg, ffprobe = shutil.which("ffmpeg"), shutil.which("ffprobe")
    if not ffmpeg or not ffprobe:
        print("needs ffmpeg and ffprobe", file=sys.stderr)
        return 1
    with open(mapping, encoding="utf-8") as f:
        events = mapping_events(f.read())
    root = os.path.dirname(os.path.abspath(mapping))
    os.makedirs(out, exist_ok=True)
    groups = {}
    for ev, files in events.items():
        groups.setdefault(group_of(ev), []).append((ev, files))
    notes = []
    for name in [g for g, _ in GROUPS] + ["other"]:
        if name not in groups:
            continue
        inputs, filters, t = [], [], 0.0
        notes.append("%s.flac" % name)
        for ev, files in groups[name]:
            for f in files:
                p = os.path.join(root, f)
                if not os.path.isfile(p):
                    notes.append("  missing: %s (%s)" % (f, ev))
                    continue
                length = seconds(ffprobe, p)
                if name == "ambience":
                    length = min(length, AMBIENCE_SECONDS)
                notes.append("  %6.1f s  %-24s %s" % (t, ev, f))
                k = len(inputs) // 2
                inputs += ["-i", p]
                filters.append("[%d:a]aformat=sample_rates=48000:channel_layouts=stereo,atrim=0:%.3f,apad=pad_dur=%.2f[a%d]"
                               % (k, max(0.05, length), GAP, k))
                t += length + GAP
        if not inputs:
            continue
        n = len(inputs) // 2
        graph = ";".join(filters) + ";" + "".join("[a%d]" % i for i in range(n)) + "concat=n=%d:v=0:a=1[out]" % n
        dest = os.path.join(out, name + ".flac")
        r = subprocess.run([ffmpeg, "-v", "error", "-y", *inputs, "-filter_complex", graph, "-map", "[out]", dest],
                           capture_output=True, text=True, check=False)
        print(("wrote %s (%d sounds, %.0f s)" % (dest, n, t)) if r.returncode == 0 else ("FAILED %s: %s" % (dest, r.stderr[:300])))
    with open(os.path.join(out, "sound_board.txt"), "w", encoding="utf-8") as f:
        f.write("\n".join(notes) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
