#!/usr/bin/env python3
"""Task 122i: the stairs, step by step, from a KHY_STAIR_TRACE=1 log.

    python3 tools/anim_weight/stair_trace.py LOG [--z0 -12 --depth 0.4 --rise 0.2 --count 9] [--steps] [--down]

Reads the "stair trace:" lines PlayerBody writes every frame on the ground and prints, for the
stairs given (walk_demo's by default: nine steps of 0.2 m, 0.4 m deep, from z = -12 going -z):

- each landing: which foot, on which tread, how many treads past the other foot (0 = the feet
  side by side on one tread, "parallel"; 1 = one tread per foot; 2 = a tread skipped);
- toe in a riser: frames a toe tip is under the top of the step it is over, and the deepest;
- the body's rise: for each landing on a higher tread, when the capsule (physics) and the drawn
  body went up half that riser, in frames from the landing (- = before the foot was down);
- shaking: the pelvis's up-down direction changes per step on the stairs and its worst
  acceleration (m/s^2), the ankles' worst acceleration while in the air.

--steps lists every landing. Exit code 0 always (it measures; check_log.py judges).
"""
import argparse
import re
import sys

LINE = re.compile(r"stair trace: f (\d+) cap (\S+) drawn (\S+) z (\S+) v (\S+)(?: sw \S+)?(?: lim \S+ lag \S+(?: cmd \S+ st \S+)?)?(?: pelvis (\S+))?(?: drop \S+ t \S+ \S+ heel \S+ \S+)?(.*)")
FOOT = re.compile(r"\| ([LR]) a (\S+) (\S+) (\S+) b (\S+) (\S+) t (\S+) (\S+) g (\S+) d (\d) L (\d)")


def parse(path):
    frames = []
    with open(path, errors="replace") as fh:
        for line in fh:
            m = LINE.search(line)
            if not m:
                continue
            f = {"f": int(m.group(1)), "cap": float(m.group(2)), "drawn": float(m.group(3)), "z": float(m.group(4)),
                 "v": float(m.group(5)), "pelvis": float(m.group(6)) if m.group(6) else None, "feet": {}}
            for fm in FOOT.finditer(m.group(7)):
                side = fm.group(1)
                vals = [float(x) for x in fm.groups()[1:9]]
                f["feet"][side] = {"ax": vals[0], "ay": vals[1], "az": vals[2], "by": vals[3], "bz": vals[4], "ty": vals[5], "tz": vals[6],
                                   "g": vals[7], "down": fm.group(10) == "1", "lock": fm.group(11) == "1"}
            frames.append(f)
    return frames


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log")
    ap.add_argument("--z0", type=float, default=-12.0, help="z of the first riser")
    ap.add_argument("--depth", type=float, default=0.4)
    ap.add_argument("--rise", type=float, default=0.2)
    ap.add_argument("--count", type=int, default=9)
    ap.add_argument("--dir", type=float, default=-1.0, help="+1 or -1: the way z goes up the stairs")
    ap.add_argument("--steps", action="store_true")
    ap.add_argument("--down", action="store_true", help="the walk goes down the stairs (treads past counted downward)")
    a = ap.parse_args()
    frames = parse(a.log)
    if not frames:
        print("stair trace: no lines (run with KHY_STAIR_TRACE=1)")
        return 0

    def tread(z):
        """0 = the floor before the stairs, 1..count the treads, count+1 the top."""
        d = (z - a.z0) * a.dir
        if d < 0:
            return 0
        return min(a.count + 1, int(d / a.depth) + 1)

    near = lambda f: -0.6 <= (f["z"] - a.z0) * a.dir <= a.depth * a.count + 0.6
    on = [f for f in frames if near(f)]
    if not on:
        print("stair trace: the body never came near the stairs")
        return 0
    # Landings: the clip's foot going down (d 0 -> 1), with the tread under its ball.
    landings = []
    prev = {}
    last_tread = {}
    for f in on:
        for s, ft in f["feet"].items():
            t = tread(ft["bz"])
            if ft["down"] and not prev.get(s, True):
                other = "R" if s == "L" else "L"
                o = last_tread.get(other)
                landings.append({"f": f["f"], "foot": s, "tread": t, "past": ((o - t) if a.down else (t - o)) if o is not None else None})
            if ft["down"]:
                last_tread[s] = t
            prev[s] = ft["down"]
    on_stairs = [l for l in landings if 1 <= l["tread"] <= a.count or (l["past"] is not None and l["tread"] == (0 if a.down else a.count + 1))]
    hist = {}
    for l in on_stairs:
        if l["past"] is None:
            continue
        hist[l["past"]] = hist.get(l["past"], 0) + 1
    alternating = sum(1 for x, y in zip(landings, landings[1:]) if x["foot"] != y["foot"])
    print(f"stair trace: {len(on)} frames near the stairs, {len(landings)} landings ({alternating} of {max(0, len(landings) - 1)} changes of foot)")
    print("  treads past the other foot per landing on the stairs: " + ", ".join(f"{k}: {hist[k]}" for k in sorted(hist)) +
          f"  (0 = side by side on one tread)")
    if a.steps:
        for l in landings:
            print(f"    frame {l['f']}: {l['foot']} lands on tread {l['tread']} ({l['past']} past the other foot)")

    # Toe tips inside a step (under the top of the ground they are over), and soles.
    worst = 0.0
    worst_at = None
    count = 0
    for f in on:
        for s, ft in f["feet"].items():
            if ft["g"] < -8:
                continue
            depth = ft["g"] - ft["ty"]
            if depth > 0.01:
                count += 1
                if depth > worst:
                    worst, worst_at = depth, (f["f"], s)
    print(f"  toe tip inside a step: {count} foot-frames over 1 cm, deepest {worst * 100:.1f} cm" +
          (f" (frame {worst_at[0]}, {worst_at[1]})" if worst_at else ""))

    # The body's rise after each landing on a higher tread: the frame (counted from the landing)
    # the capsule and the drawn body first came within half a riser of that tread's height.
    idx = {f["f"]: i for i, f in enumerate(on)}
    cap_lags, drawn_lags = [], []
    for l in on_stairs:
        if a.down or l["past"] is None or l["past"] < 1 or l["f"] not in idx or l["tread"] > a.count:
            continue
        i = idx[l["f"]]
        y = a.rise * l["tread"]
        start = max(0, i - 40)
        tc = next((on[j]["f"] - l["f"] for j in range(start, min(len(on), i + 60)) if on[j]["cap"] > y - 0.5 * a.rise), None)
        td = next((on[j]["f"] - l["f"] for j in range(start, min(len(on), i + 60)) if on[j]["drawn"] > y - 0.5 * a.rise), None)
        if tc is not None:
            cap_lags.append(tc)
        if td is not None:
            drawn_lags.append(td)

    def stats(xs):
        if not xs:
            return "none"
        xs = sorted(xs)
        return f"median {xs[len(xs) // 2]:+d}, min {xs[0]:+d}, max {xs[-1]:+d} frames"
    print(f"  half a riser up after the landing: capsule {stats(cap_lags)}; drawn body {stats(drawn_lags)}  (- = before the foot is down)")

    # Shaking: the pelvis going up and down, and its acceleration.
    ys = [f["pelvis"] for f in on if f["pelvis"] is not None]
    turns = 0
    worst_acc = 0.0
    dt = 1.0 / 60.0
    for k in range(2, len(ys)):
        v1 = ys[k] - ys[k - 1]
        v0 = ys[k - 1] - ys[k - 2]
        if abs(v1) > 2e-4 and abs(v0) > 2e-4 and (v1 > 0) != (v0 > 0):
            turns += 1
        worst_acc = max(worst_acc, abs(v1 - v0) / (dt * dt))
    steps = max(1, len(on_stairs))
    feet_acc = 0.0
    for s in ("L", "R"):
        p = [(f["feet"][s]["ax"], f["feet"][s]["ay"], f["feet"][s]["az"]) for f in on if s in f["feet"]]
        for k in range(2, len(p)):
            acc = sum(((p[k][c] - 2 * p[k - 1][c] + p[k - 2][c]) / (dt * dt)) ** 2 for c in range(3)) ** 0.5
            feet_acc = max(feet_acc, acc)
    print(f"  pelvis: {turns} up/down turns ({turns / steps:.1f} a step), worst {worst_acc:.1f} m/s^2; ankles worst {feet_acc:.0f} m/s^2")
    return 0


if __name__ == "__main__":
    sys.exit(main())
