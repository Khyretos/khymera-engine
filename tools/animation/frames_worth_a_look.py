#!/usr/bin/env python3
"""G531: the frames of an animation proof run worth a look, from the motion verifier's own lines.

    python3 tools/animation/frames_worth_a_look.py LOG OUT_DIR [--frames DIR | --film FILM.mp4] [--offset N] [--most 12]
                                                    [--gap 0.25] [--soft] [--dry-run]

A proof run with KHY_VERIFY_MOTION=1 writes a line for each frame the player's drawn body breaks a rule
(khy/MotionVerifier.h: a hand inside the body, a sole under the floor, a foot floating or half off an edge,
crossed legs, a limb through a wall, a joint past its range ...):

    motion verifier at 12.34 s (walk / state 0): footing foot_l heel into the ground 0.012 m past [frame 741, ...]

Films are long and the faults are a few moments; this keeps only those moments, the way just-add-z's
"check-work" step saves only the frames worth a look (https://github.com/lurkar/just-add-z, MIT; idea only,
no code taken). Lines closer than --gap seconds are one moment; each moment is scored (how many frames it
lasted, how many kinds of fault, the worst amount past its limit) and the --most best are kept. For each the
frame where it was worst is copied from --frames (the run's numbered shots, KHY_SHOTS=frame:path, as
tools/anim_weight/record.sh makes them; the nearest shot is taken) or cut from --film with ffmpeg (at the
verifier's clock), into OUT_DIR, with OUT_DIR/index.md listing each: when, how long, what broke and by how
much, and the picture. --offset is the app frame of the verifier's first frame (the shots are named by app
frame; the verifier counts from its own start) or, with --film, the film's time of the verifier's 0 s.

Twitches, floating feet and toe tips are soft (reported, not a gate: MotionVerifier::Report::pass); they are
left out unless --soft. --dry-run writes index.md and prints the copies or ffmpeg commands without doing them.
Exit code 0 always: it picks pictures, the verifier and check_log.py judge. Standard library only.
"""
import argparse
import os
import re
import shutil
import subprocess
import sys

# MotionVerifier::kindName, longest first so "toe tip" and "crossed legs" are not read as one word.
KINDS = ["crossed legs", "toe tip", "joint", "overlap", "grip", "reach", "balance", "airborne", "footing", "fluidity", "twitch",
         "floating", "socket", "through"]
SOFT = {"twitch", "floating", "toe tip"}
LINE = re.compile(r"motion verifier at (-?[0-9.]+) s \((.*?)\): (.*) \[frame (\d+)")
ITEM = re.compile(r"^(" + "|".join(re.escape(k) for k in KINDS) + r") (.+) (-?[0-9.]+(?:e[-+]?\d+)?) (\S+) past$")


def parse_line(text):
    """One verifier line: (seconds, context, frame, [(kind, part, amount, unit)]) or None."""
    m = LINE.search(text)
    if not m:
        return None
    faults = []
    for item in m.group(3).split(", "):
        f = ITEM.match(item.strip())
        if f:
            faults.append((f.group(1), f.group(2), float(f.group(3)), f.group(4)))
    if not faults:
        return None
    return float(m.group(1)), m.group(2), int(m.group(4)), faults


def read_log(path):
    out = []
    with open(path, encoding="utf-8", errors="replace") as fh:
        for line in fh:
            row = parse_line(line)
            if row:
                out.append(row)
    return out


def moments(rows, gap=0.25, soft=False):
    """Rows closer than `gap` seconds grouped into moments, soft kinds dropped unless `soft`."""
    groups = []
    for t, context, frame, faults in rows:
        kept = [f for f in faults if soft or f[0] not in SOFT]
        if not kept:
            continue
        if groups and t - groups[-1]["end"] <= gap:
            g = groups[-1]
        else:
            g = {"start": t, "end": t, "lines": 0, "kinds": {}, "worst": None}
            groups.append(g)
        g["end"] = t
        g["lines"] += 1
        for kind, part, amount, unit in kept:
            key = (kind, part)
            g["kinds"][key] = max(g["kinds"].get(key, (0.0, unit))[0], amount), unit
            if g["worst"] is None or amount > g["worst"]["amount"]:
                g["worst"] = {"t": t, "frame": frame, "context": context, "kind": kind, "part": part, "amount": amount, "unit": unit}
    return groups


def score(m):
    """Longer, more kinds of fault and further past the limit: worth more of a look."""
    kinds = {k for k, _ in m["kinds"]}
    return (m["lines"] * len(kinds), m["worst"]["amount"])


def pick(groups, most=12):
    """The `most` best moments, in the order they happened."""
    best = sorted(groups, key=score, reverse=True)[:max(0, most)]
    return sorted(best, key=lambda g: g["start"])


def nearest_shot(folder, frame):
    """The shot in `folder` named by the frame nearest `frame` (00741.png, frame-741.jpg ...), or None."""
    best, dist = None, None
    for name in os.listdir(folder):
        m = re.search(r"(\d+)\.(png|jpg|jpeg)$", name, re.I)
        if not m:
            continue
        d = abs(int(m.group(1)) - frame)
        if dist is None or d < dist:
            best, dist = os.path.join(folder, name), d
    return best


def describe(m):
    parts = ", ".join(f"{kind} {part} {amount:.3g} {unit}" for (kind, part), (amount, unit) in sorted(m["kinds"].items()))
    return parts


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("log")
    ap.add_argument("out")
    src = ap.add_mutually_exclusive_group()
    src.add_argument("--frames", help="the run's numbered shots (named by app frame)")
    src.add_argument("--film", help="the run's film (cut at the verifier's clock with ffmpeg)")
    ap.add_argument("--offset", type=float, default=0.0, help="app frame (or film seconds) of the verifier's start")
    ap.add_argument("--most", type=int, default=12, help="how many moments to keep")
    ap.add_argument("--gap", type=float, default=0.25, help="seconds between lines that are still one moment")
    ap.add_argument("--soft", action="store_true", help="also twitches, floating feet and toe tips")
    ap.add_argument("--dry-run", action="store_true", help="index.md only; print the copies and cuts")
    a = ap.parse_args(argv)

    rows = read_log(a.log)
    groups = moments(rows, a.gap, a.soft)
    kept = pick(groups, a.most)
    os.makedirs(a.out, exist_ok=True)
    lines = [f"# Frames worth a look: {os.path.basename(a.log)}", "",
             f"{len(rows)} verifier lines, {len(groups)} moments, {len(kept)} kept (G531, tools/animation/frames_worth_a_look.py).", ""]
    for i, m in enumerate(kept, 1):
        w = m["worst"]
        name = f"look-{i:02d}-{w['t']:.2f}s.png"
        picture = ""
        if a.frames:
            shot = nearest_shot(a.frames, int(round(w["frame"] + a.offset)))
            if shot:
                name = f"look-{i:02d}-{w['t']:.2f}s{os.path.splitext(shot)[1]}"
                print(f"copy {shot} -> {os.path.join(a.out, name)}")
                if not a.dry_run:
                    shutil.copyfile(shot, os.path.join(a.out, name))
                picture = name
        elif a.film:
            cmd = ["ffmpeg", "-loglevel", "error", "-y", "-ss", f"{w['t'] + a.offset:.3f}", "-i", a.film, "-frames:v", "1", os.path.join(a.out, name)]
            print(" ".join(cmd))
            if not a.dry_run and shutil.which("ffmpeg"):
                subprocess.run(cmd, check=False)
            picture = name
        lines.append(f"## {i}. {m['start']:.2f} to {m['end']:.2f} s, {m['lines']} line(s): {w['context']}")
        lines.append(f"- worst: {w['kind']} {w['part']} {w['amount']:.3g} {w['unit']} past, at {w['t']:.2f} s (verifier frame {w['frame']})")
        lines.append(f"- all: {describe(m)}")
        if picture:
            lines.append(f"- picture: ![{w['kind']} at {w['t']:.2f} s]({picture})")
        lines.append("")
    if not kept:
        lines.append("Nothing to look at: no hard break" + ("" if a.soft else " (soft kinds left out; --soft adds them)") + ".")
    with open(os.path.join(a.out, "index.md"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")
    print(f"frames worth a look: {len(kept)} of {len(groups)} moments -> {os.path.join(a.out, 'index.md')}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
