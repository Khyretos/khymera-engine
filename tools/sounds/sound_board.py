#!/usr/bin/env python3
"""Listen to the sound mapping without running a game (task 145).

    python3 tools/sounds/sound_board.py assets/sounds/sound_events.yaml OUT_DIR

Writes one file per group of events into OUT_DIR (impacts.flac,
footsteps.flac, breaks.flac, ui.flac, guns.flac, nature.flac,
ambience.flac, other.flac): every file of every event in the group, one
after the other with a short gap (ambience: the first 12 s of each), and
OUT_DIR/sound_board.txt saying which sound plays when. Needs ffmpeg.

Before and after a change of the mapping (task 145b):

    python3 tools/sounds/sound_board.py --snapshot assets/sounds/sound_events.yaml BEFORE_DIR
        (before re-running map_sounds.py: the mapping and the files it
        names, copied, so the old picks can still be heard afterwards)
    python3 tools/sounds/sound_board.py --compare BEFORE_DIR/sound_events.yaml \
        assets/sounds/sound_events.yaml OUT_DIR

--compare writes OUT_DIR/compare-<group>.flac: for every event whose
files changed, its old first file, a second of silence, then
its new first file (ambience: 10 s each), and OUT_DIR/compare.md, a
table of what plays when, before and after.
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


def snapshot(mapping, dest):
    with open(mapping, encoding="utf-8") as f:
        events = mapping_events(f.read())
    root = os.path.dirname(os.path.abspath(mapping))
    os.makedirs(dest, exist_ok=True)
    shutil.copyfile(mapping, os.path.join(dest, os.path.basename(mapping)))
    copied = 0
    for files in events.values():
        for rel in files:
            src, dst = os.path.join(root, rel), os.path.join(dest, rel)
            if os.path.isfile(src) and not os.path.isfile(dst):
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                shutil.copyfile(src, dst)
                copied += 1
    print("snapshot of %s: %d files in %s" % (mapping, copied, dest))
    return 0


def render(ffmpeg, parts, dest):
    """parts: [(path, seconds, gap after)] -> one FLAC."""
    inputs, filters = [], []
    for k, (path, length, gap) in enumerate(parts):
        inputs += ["-i", path]
        filters.append("[%d:a]aformat=sample_rates=48000:channel_layouts=stereo,atrim=0:%.3f,apad=pad_dur=%.2f[a%d]"
                       % (k, max(0.05, length), gap, k))
    n = len(parts)
    graph = ";".join(filters) + ";" + "".join("[a%d]" % i for i in range(n)) + "concat=n=%d:v=0:a=1[out]" % n
    r = subprocess.run([ffmpeg, "-v", "error", "-y", *inputs, "-filter_complex", graph, "-map", "[out]", dest],
                       capture_output=True, text=True, check=False)
    return r.returncode == 0, r.stderr[:300]


def compare(before, after, out):
    ffmpeg, ffprobe = shutil.which("ffmpeg"), shutil.which("ffprobe")
    if not ffmpeg or not ffprobe:
        print("needs ffmpeg and ffprobe", file=sys.stderr)
        return 1
    with open(before, encoding="utf-8") as f:
        old = mapping_events(f.read())
    with open(after, encoding="utf-8") as f:
        new = mapping_events(f.read())
    old_root, new_root = (os.path.dirname(os.path.abspath(x)) for x in (before, after))
    os.makedirs(out, exist_ok=True)
    rows = ["# Sound picks before and after", "",
            "Each event whose files changed: in `compare-<group>.flac` its old first file plays, then a second of silence, "
            "then its new first file. Ambience: 10 s of each.", "",
            "| Group | At | Event | Before | After |", "|---|---|---|---|---|"]
    groups = {}
    for ev in sorted(set(old) | set(new)):
        if old.get(ev, []) != new.get(ev, []):
            groups.setdefault(group_of(ev), []).append(ev)
    for name in [g for g, _ in GROUPS] + ["other"]:
        if name not in groups:
            continue
        parts, t = [], 0.0
        for ev in groups[name]:
            o = old.get(ev, [])[:1]
            n = new.get(ev, [])[:1]
            row = [name, "%.1f s" % t, "`%s`" % ev]
            for files, root in ((o, old_root), (n, new_root)):
                if not files:
                    row.append("(silent)")
                    continue
                p = os.path.join(root, files[0])
                if not os.path.isfile(p):
                    row.append("missing: %s" % files[0])
                    continue
                length = seconds(ffprobe, p)
                length = min(length, 10.0 if name == "ambience" else 4.0)
                parts.append((p, length, 1.0))
                row.append(files[0])
                t += length + 1.0
            t += 1.0
            if parts:
                parts[-1] = (parts[-1][0], parts[-1][1], 2.0)  # a longer pause before the next event
            rows.append("| " + " | ".join(row) + " |")
        if parts:
            dest = os.path.join(out, "compare-%s.flac" % name)
            ok, err = render(ffmpeg, parts, dest)
            print(("wrote %s (%d sounds)" % (dest, len(parts))) if ok else ("FAILED %s: %s" % (dest, err)))
    with open(os.path.join(out, "compare.md"), "w", encoding="utf-8") as f:
        f.write("\n".join(rows) + "\n")
    print("wrote " + os.path.join(out, "compare.md"))
    return 0


def main():
    if len(sys.argv) == 4 and sys.argv[1] == "--snapshot":
        return snapshot(sys.argv[2], sys.argv[3])
    if len(sys.argv) == 5 and sys.argv[1] == "--compare":
        return compare(sys.argv[2], sys.argv[3], sys.argv[4])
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
