#!/usr/bin/env python3
"""Foot plants and trunk lean from a walk_demo log run with KHY_STAIR_TRACE=1 (Kees 2026-12-07: "when he plants the step,
he kind of jerks into the spot"; "leans almost 100 degrees forward" getting on and off the stairs, watched at 15-19 fps).

    python3 tools/anim_weight/plant_and_lean.py LOG --fps 60 [--csv OUT.csv]

Per frame: the trunk's lean (pelvis to neck against straight up, + forward). Per plant (a foot the trace marks down after
it was up): how fast the drawn ankle moved in the frames just before it landed and the largest jump of the ankle in the
3 frames after (a snap: the foot put into place at once), in cm and in m/s. The same game time at another frame rate
should give the same numbers: animation is frame-rate independent.
"""
import argparse
import csv
import math
import re
import statistics

FRAME = re.compile(r"stair trace: f (\d+) cap (\S+) drawn (\S+) z (\S+) v (\S+) sw (\S+)")
FOOT = re.compile(r"\| ([LR]) a (\S+) (\S+) (\S+) b \S+ \S+ t \S+ \S+ g \S+ d (\d)")
LEAN = re.compile(r"\| lean (\S+) (\S+)")
STAIRS = re.compile(r"onStairs (\d)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("--fps", type=float, default=60.0)
    ap.add_argument("--csv")
    a = ap.parse_args()
    dt = 1.0 / a.fps
    rows = []
    with open(a.log, errors="replace") as f:
        for line in f:
            m = FRAME.search(line)
            if not m:
                continue
            feet = {k: (float(x), float(y), float(z), int(d)) for k, x, y, z, d in FOOT.findall(line)}
            ln = LEAN.search(line)
            st = STAIRS.search(line)
            rows.append({"f": int(m.group(1)), "speed": float(m.group(5)), "z": float(m.group(4)), "feet": feet,
                         "lean": float(ln.group(1)) if ln else None, "side": float(ln.group(2)) if ln else None,
                         "stairs": int(st.group(1)) if st else 0})
    if not rows:
        print("no stair trace lines (KHY_STAIR_TRACE=1)")
        return
    leans = [r["lean"] for r in rows if r["lean"] is not None]
    print(f"{len(rows)} frames on the ground at {a.fps:.0f} fps ({len(rows) * dt:.1f} s)")
    if leans:
        worst = max(rows, key=lambda r: abs(r["lean"] or 0))
        print(f"trunk lean forward: median {statistics.median(leans):+.1f}, max {max(leans):+.1f}, min {min(leans):+.1f} degrees "
              f"(worst at frame {worst['f']}, {'on stairs' if worst['stairs'] else 'flat'}, {worst['speed']:.2f} m/s)")
        # Around the stairs: the frames within 0.5 s of getting on or off.
        edges = [i for i in range(1, len(rows)) if rows[i]["stairs"] != rows[i - 1]["stairs"]]
        near = set()
        for e in edges:
            for k in range(max(0, e - int(0.5 * a.fps)), min(len(rows), e + int(0.5 * a.fps))):
                near.add(k)
        nl = [rows[k]["lean"] for k in near if rows[k]["lean"] is not None]
        if nl:
            print(f"within 0.5 s of getting on or off the stairs ({len(edges)} times): max forward {max(nl):+.1f}, back {min(nl):+.1f} degrees")
    plants = []
    for side in "LR":
        for i in range(1, len(rows)):
            p, c = rows[i - 1]["feet"].get(side), rows[i]["feet"].get(side)
            if not p or not c or p[3] or not c[3]:
                continue
            # A plant that stays: down this frame and the next 3 (a one-frame "down" mid-swing is the trace's guess, not a landing).
            if any(not rows[k]["feet"].get(side) or not rows[k]["feet"][side][3] for k in range(i, min(len(rows), i + 4))) or i + 4 > len(rows):
                continue
            def pos(k):
                q = rows[k]["feet"].get(side)
                return (q[0], q[1], q[2]) if q else None
            before = [pos(k) for k in range(max(0, i - 2), i + 1)]
            after = [pos(k) for k in range(i, min(len(rows), i + 4))]
            if None in before or None in after or len(after) < 2:
                continue
            # A teleport (the proof putting the body back for its next part) is no snap: the capsule moving further than it can.
            if any(abs(rows[k]["z"] - rows[k - 1]["z"]) > 2.0 * max(rows[k]["speed"], 1.0) / a.fps + 0.05 for k in range(max(1, i - 2), min(len(rows), i + 4))):
                continue
            v_in = math.dist(before[-1], before[-2]) / dt if len(before) >= 2 else 0.0
            jump = max(math.dist(after[k], after[k - 1]) for k in range(1, len(after)))
            plants.append((rows[i]["f"], side, v_in, jump, jump / dt, rows[i]["stairs"]))
    if plants:
        print(f"{len(plants)} plants: ankle speed landing median {statistics.median(p[2] for p in plants):.2f} m/s; "
              f"largest move in the 3 frames after: median {100 * statistics.median(p[3] for p in plants):.1f} cm, "
              f"max {100 * max(p[3] for p in plants):.1f} cm ({max(p[4] for p in plants):.2f} m/s)")
        for f_, side, v_in, jump, vj, stairs in sorted(plants, key=lambda p: -p[3])[:8]:
            print(f"  frame {f_} {side}{' stairs' if stairs else ''}: landing {v_in:.2f} m/s, then {100 * jump:.1f} cm in a frame ({vj:.2f} m/s)")
    if a.csv:
        with open(a.csv, "w", newline="") as f:
            w = csv.writer(f)
            w.writerow(["frame", "lean", "side", "stairs", "speed"])
            for r in rows:
                w.writerow([r["f"], r["lean"], r["side"], r["stairs"], r["speed"]])


if __name__ == "__main__":
    main()
