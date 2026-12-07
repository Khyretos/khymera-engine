#!/usr/bin/env python3
"""The stairs proof's report (tools/anim_weight/stairs_proof.sh; walk_demo START=stairsproof).

    python3 tools/anim_weight/stairs_proof.py LOG OUT_DIR [--frames DIR]

Reads a walk_demo log run with KHY_STAIR_TRACE=1 KHY_ANIM_STATS=1 KHY_VERIFY_MOTION=1 and writes:

- OUT_DIR/report.md: per part of the scenario (walk up, turn about at the top, quick turns...)
  the frames it took and what broke, then every problem with its frame and time;
- OUT_DIR/timeline.csv: every frame: the part, the capsule, the drawn body, the pelvis, both
  ankles, which foot stands, and the checks below;
- with --frames DIR (the run's screenshots, NNNNN.png): each picture gets the frame, the time, the
  part and the frame's problems written on it in red, for the video.

The checks, per frame on the ground:

- squat: the hips sunk over every standing leg. For each foot the clip has down, the pelvis's
  height over its ankle as a share of the same height standing still on flat ground (measured at
  the start). Below 0.82 on every standing foot for 6 frames (0.1 s) or more is a squat: no leg
  carries the body near straight (Kees: "hips over the support foot").
- sunk: a standing foot's ball more than 2 cm under the ground under its toe (a foot in a tread).
- sole: a standing foot's sole (every sole vertex of the mesh: CharacterIk::sole) more than 5 mm into
  what is under it (a heel through a stair's edge; Kees allows half a millimetre of "pressure").
- jump: the pelvis moving more than 4 cm up or down in one frame, or its vertical acceleration
  over 60 m/s^2 (a pop).
- crossed: the feet crossed (Kees 2026-12-01: "never cross your legs"): the right foot's middle (ankle to ball) left
  of the left foot's, seen along the facing, by more than 2 cm, 2 frames or more, on the ground.
- lined up: both feet standing within 5 cm of one line along the facing (one behind the other), 6 frames or more.
- narrow: standing still (both feet down, not moving, 0.5 s into the stand) with the feet closer than 12 cm apart
  sideways (about half a body width is the rest stance).
- off balance: standing still with the centre of mass (pelvis, chest, head) more than 3 cm outside the feet
  (the hull of both ankles and balls): no lean with the feet together.
- verifier: every problem the engine's motion verifier (khy/MotionVerifier.h) logged: joints
  past a person's range, balance lost, both feet up without a jump, twitches.

Exit code 0 always (it measures and reports).
"""
import argparse
import csv
import os
import re
import statistics
import sys

TRACE = re.compile(r"stair trace: f (\d+) cap (\S+) drawn (\S+) z (\S+) v (\S+) sw (\S+)(?: lim \S+ lag \S+(?: cmd \S+ st \S+)?)? pelvis (\S+) drop \S+ t (\S+) (\S+)(.*)")
FOOT = re.compile(r"\| ([LR]) a (\S+) (\S+) (\S+) b (\S+) (\S+) t (\S+) (\S+) g (\S+) d (\d)(?: L \d+ sole (\S+) (\S+))?")
MARK = re.compile(r"walk: proof (.+) at ([0-9.]+) s")
SHOT = re.compile(r"frame (\d+): screenshot")
BAL = re.compile(r"\| bal (\S+) (\S+) (\S+) (\S+) (\S+) (\S+) (\S+) (\S+)")
VERIFY = re.compile(r"motion verifier at ([0-9.]+) s \([^)]*\): (.*) \[frame")
SQUAT_SHARE, SQUAT_FRAMES = 0.82, 6
SUNK_M, JUMP_M, ACCEL = 0.02, 0.04, 60.0
# The game's fixed step (KHY_FIXED_DT; stairs_proof.sh KHY_PROOF_FPS): a pelvis jump is JUMP_M in a 60 fps frame, as a speed
# (2.4 m/s) at any frame rate, so 15 fps is held to the same motion (Kees 2026-12-07: animation must be frame-rate independent).
FPS = 60.0
CROSS_M, CROSS_FRAMES, LINE_M, LINE_FRAMES, NARROW_M, OFF_M = 0.02, 2, 0.05, 6, 0.12, 0.03
# A standing sole deeper than this in what is under it (Kees 2026-11-30: half a millimetre of "pressure" is fine; past it a
# heel through a stair's edge). Every sole vertex of the mesh.
SOLE_M = 0.005


SHOTS = {}  # the game's frame of a screenshot -> the trace frame logged last before it


def parse(path):
    frames, part, pending = [], "start", []
    with open(path, errors="replace") as fh:
        for line in fh:
            m = SHOT.search(line)
            if m:
                if frames:
                    SHOTS[int(m.group(1))] = frames[-1]["f"]
                continue
            m = MARK.search(line)
            if m:
                part = m.group(1)
                continue
            m = VERIFY.search(line)
            if m:
                pending.append(m.group(2))
                continue
            m = TRACE.search(line)
            if not m:
                continue
            st = re.search(r"\| state (\d+)", m.group(10))
            f = {"f": int(m.group(1)), "cap": float(m.group(2)), "drawn": float(m.group(3)), "z": float(m.group(4)), "v": float(m.group(5)),
                 "pelvis": float(m.group(7)), "part": part, "feet": {}, "verify": pending, "air": bool(st) and st.group(1) != "0"}
            pending = []
            sw = float(m.group(6))
            swing = {"L": float(m.group(8)), "R": float(m.group(9))}  # the stair gait's swing phase, -1 = planted
            for fm in FOOT.finditer(m.group(10)):
                side = fm.group(1)
                # Standing: the clip has it down and, on stairs, the stair gait has it planted (a clip's
                # foot-down under a stepped swing is a foot in the air).
                down = fm.group(10) == "1" and (sw < 0.5 or swing[side] < 0.0)
                f["feet"][side] = {"ax": float(fm.group(2)), "az": float(fm.group(4)), "bz": float(fm.group(6)),
                                   "ay": float(fm.group(3)), "by": float(fm.group(5)), "g": float(fm.group(9)), "down": down,
                                   "sole": float(fm.group(11)) if fm.group(11) else 0.0, "soleAt": float(fm.group(12)) if fm.group(12) else -1.0}
            b = BAL.search(m.group(10))
            if b and len(f["feet"]) == 2:
                v = [float(x) for x in b.groups()]
                f["bal"] = {"fwd": (v[0], v[1]), "com": (v[4], v[5])}
                f["feet"]["L"]["bx"], f["feet"]["R"]["bx"] = v[6], v[7]
            frames.append(f)
    return frames


def hull(points):
    pts = sorted(set(points))
    if len(pts) < 3:
        return pts
    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo, hi = [], []
    for p in pts:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], p) <= 0:
            lo.pop()
        lo.append(p)
    for p in reversed(pts):
        while len(hi) >= 2 and cross(hi[-2], hi[-1], p) <= 0:
            hi.pop()
        hi.append(p)
    return lo[:-1] + hi[:-1]


def outside(p, poly):
    """How far point p is outside the convex polygon poly (0 inside)."""
    if len(poly) < 3:
        return 0.0
    inside = all((b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]) >= 0 for a, b in zip(poly, poly[1:] + poly[:1]))
    if inside:
        return 0.0
    best = 1e9
    for a, b in zip(poly, poly[1:] + poly[:1]):
        dx, dy = b[0] - a[0], b[1] - a[1]
        t = max(0.0, min(1.0, ((p[0] - a[0]) * dx + (p[1] - a[1]) * dy) / max(dx * dx + dy * dy, 1e-12)))
        best = min(best, ((p[0] - a[0] - t * dx) ** 2 + (p[1] - a[1] - t * dy) ** 2) ** 0.5)
    return best


def balance(f, runs):
    """Kees 2026-12-01: feet apart, never crossed or lined up, the body over its feet standing still."""
    if "bal" not in f or f["air"] or "bx" not in f["feet"]["L"]:
        runs["cross"] = runs["line"] = 0
        return
    fx, fz = f["bal"]["fwd"]
    n = (fx * fx + fz * fz) ** 0.5
    if n < 1e-3:
        return
    fx, fz = fx / n, fz / n
    rx, rz = -fz, fx  # the body's right (facing x up)
    mid = {k: ((ft["ax"] + ft["bx"]) / 2, (ft["az"] + ft["bz"]) / 2) for k, ft in f["feet"].items()}
    sep = (mid["R"][0] - mid["L"][0]) * rx + (mid["R"][1] - mid["L"][1]) * rz
    f["sep"] = sep
    runs["cross"] = runs["cross"] + 1 if sep < -CROSS_M else 0
    if runs["cross"] >= CROSS_FRAMES:
        f["problems"].append(f"crossed: the right foot {100 * -sep:.0f} cm left of the left one")
    both = all(ft["down"] for ft in f["feet"].values())
    runs["line"] = runs["line"] + 1 if both and abs(sep) < LINE_M else 0
    if runs["line"] >= LINE_FRAMES:
        f["problems"].append(f"lined up: both feet down {100 * abs(sep):.0f} cm apart sideways")
    still = both and abs(f["v"]) < 0.05
    runs["still"] = runs["still"] + 1 if still else 0
    if runs["still"] >= 30:
        if sep < NARROW_M:
            f["problems"].append(f"narrow: standing with the feet {100 * sep:.0f} cm apart")
        pts = [(ft["ax"], ft["az"]) for ft in f["feet"].values()] + [(ft["bx"], ft["bz"]) for ft in f["feet"].values()]
        off = outside(f["bal"]["com"], hull(pts))
        if off > OFF_M:
            f["problems"].append(f"off balance: the centre of mass {100 * off:.0f} cm outside the feet, standing")


def check(frames):
    # Standing still on flat ground before the first part: the pelvis's height over the ankles.
    ref = [f["pelvis"] - min(ft["ay"] for ft in f["feet"].values()) for f in frames
           if f["part"] == "start" and abs(f["v"]) < 0.01 and len(f["feet"]) == 2 and all(ft["down"] for ft in f["feet"].values())]
    ref = ref[len(ref) // 3:] if len(ref) > 6 else ref
    stand = statistics.median(ref) if ref else 0.80
    run = 0
    runs = {"cross": 0, "line": 0, "still": 0}
    for i, f in enumerate(frames):
        f["problems"] = []
        balance(f, runs)
        shares = [(f["pelvis"] - ft["ay"]) / stand for ft in f["feet"].values() if ft["down"]]
        f["share"] = max(shares) if shares else None
        if f["share"] is not None and f["share"] < SQUAT_SHARE:
            run += 1
        else:
            run = 0
        f["squat"] = run >= SQUAT_FRAMES
        if f["squat"]:
            f["problems"].append(f"squat: hips at {f['share']:.2f} of standing over the best standing leg")
        for side, ft in f["feet"].items():
            if ft["down"] and ft["by"] < ft["g"] - SUNK_M:
                f["problems"].append(f"sunk: {side} foot {100 * (ft['g'] - ft['by']):.0f} cm in the ground")
            if ft["down"] and ft["sole"] > SOLE_M:
                a = ft["soleAt"]
                at = "sole" if a < 0 else "heel" if a < 0.3 else "toe" if a > 0.7 else "middle of the sole"
                f["problems"].append(f"sole: {side} {at} {1000 * ft['sole']:.0f} mm in what it stands on")
        if i >= 2 and frames[i - 1]["f"] == f["f"] - 1 and frames[i - 2]["f"] == f["f"] - 2:
            d = f["pelvis"] - frames[i - 1]["pelvis"]
            acc = (f["pelvis"] - 2 * frames[i - 1]["pelvis"] + frames[i - 2]["pelvis"]) * FPS * FPS
            if abs(d) * FPS > JUMP_M * 60.0:
                f["problems"].append(f"jump: pelvis {100 * d:+.1f} cm in a frame")
            elif abs(acc) > ACCEL:
                f["problems"].append(f"jump: pelvis {acc:+.0f} m/s^2")
        for v in f["verify"]:
            f["problems"].append("verifier: " + v)
    return stand


def write(frames, stand, out):
    os.makedirs(out, exist_ok=True)
    first = frames[0]["f"] if frames else 0
    with open(os.path.join(out, "timeline.csv"), "w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(["frame", "time_s", "part", "capsule_y", "drawn_y", "pelvis_y", "L_ankle_y", "L_down", "R_ankle_y", "R_down", "hips_share", "problems"])
        for f in frames:
            L, R = f["feet"].get("L", {}), f["feet"].get("R", {})
            w.writerow([f["f"], f"{(f['f'] - first) / FPS:.2f}", f["part"], f["cap"], f["drawn"], f["pelvis"], L.get("ay", ""), int(L.get("down", 0)),
                        R.get("ay", ""), int(R.get("down", 0)), "" if f["share"] is None else f"{f['share']:.3f}", " | ".join(f["problems"])])
    parts, order = {}, []
    for f in frames:
        if f["part"] not in parts:
            parts[f["part"]] = []
            order.append(f["part"])
        parts[f["part"]].append(f)
    # Parts repeat (two "walk up"s): number them in order.
    seen, rows = {}, []
    cur, curName = [], None
    for f in frames:
        if f["part"] != curName:
            if cur:
                rows.append((curName, cur))
            cur, curName = [], f["part"]
        cur.append(f)
    if cur:
        rows.append((curName, cur))
    lines = ["# Stairs proof", "",
             f"Standing on flat ground, the pelvis is {stand:.3f} m over the ankles (the reference for squat).", "",
             "| # | part | frames | time | lowest hips share | squat | sunk | sole | jump | crossed | lined up | narrow | off balance | verifier |",
             "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|"]
    total = {"squat": 0, "sunk": 0, "sole": 0, "jump": 0, "crossed": 0, "lined up": 0, "narrow": 0, "off balance": 0, "verifier": 0}
    for n, (name, fs) in enumerate(rows, 1):
        if name == "start":
            continue
        c = {k: sum(1 for f in fs if any(p.startswith(k) for p in f["problems"])) for k in total}
        for k in total:
            total[k] += c[k]
        low = min((f["share"] for f in fs if f["share"] is not None), default=None)
        lines.append(f"| {n} | {name} | {fs[0]['f']}-{fs[-1]['f']} | {(fs[0]['f'] - first) / FPS:.1f}-{(fs[-1]['f'] - first) / FPS:.1f} s | "
                     f"{'' if low is None else f'{low:.2f}'} | {c['squat']} | {c['sunk']} | {c['sole']} | {c['jump']} | {c['crossed']} | {c['lined up']} | {c['narrow']} | {c['off balance']} | {c['verifier']} |")
    # Jumps (the jump proof): each time the controller is off the ground for 8 frames or more, the landing after it. The GMB
    # landing (gmb.io/jump: absorb with the knees and hips, the landing looks like the start position): the hips come down
    # to between 0.65 and 0.92 of standing in the 0.5 s after touch-down. Over 0.92: a stiff landing; under 0.65: a collapse.
    land = []
    air = 0
    for i, f in enumerate(frames):
        # In the air: the controller off the ground (the trace's state; the clip's feet are up in a wind-up's crouch too).
        # The stair trace skips frames in the air, so a gap in its frame count is time in the air as well.
        if f["air"]:
            air += 1
            continue
        if i > 0 and f["f"] - frames[i - 1]["f"] > 1:
            air += f["f"] - frames[i - 1]["f"] - 1
        if air >= 8:
            after = [g for g in frames[i:i + 30] if g["share"] is not None]
            low = min((g["share"] for g in after), default=None)
            verdict = "no data" if low is None else "stiff" if low > 0.92 else "collapse" if low < 0.65 else "absorbed"
            land.append((f, air, low, verdict))
        air = 0
    if land:
        lines += ["", "## Landings", "", "| frame | time | part | in the air | lowest hips share after | verdict |", "|---|---|---|---|---|---|"]
        for f, n, low, verdict in land:
            lines.append(f"| {f['f']} | {(f['f'] - first) / FPS:.2f} s | {f['part']} | {n} frames | {'' if low is None else f'{low:.2f}'} | {verdict} |")
    lines += ["", "Frames with a problem (after the start): " + ", ".join(f"{k} {v}" for k, v in total.items()) + ".", "",
              "## Every problem", ""]
    for f in frames:
        if f["part"] != "start" and f["problems"]:
            lines.append(f"- frame {f['f']} ({(f['f'] - first) / FPS:.2f} s, {f['part']}): " + "; ".join(p[:160] for p in f["problems"]))
    with open(os.path.join(out, "report.md"), "w") as fh:
        fh.write("\n".join(lines) + "\n")
    return total


def annotate(frames, folder, title):
    from PIL import Image, ImageDraw
    by = {f["f"]: f for f in frames}
    first = frames[0]["f"] if frames else 0
    shots = sorted(p for p in os.listdir(folder) if p.endswith(".png"))
    # The screenshots are numbered by the game's frame (KHY_SHOTS); the trace has its own count:
    # each picture gets the trace frame the log wrote last before it.
    for name in shots:
        n = int(os.path.splitext(name)[0])
        f = by.get(SHOTS.get(n, -1))
        im = Image.open(os.path.join(folder, name)).convert("RGB")
        d = ImageDraw.Draw(im)
        text = f"{title}  frame {n}"
        if f:
            text += f"  {(f['f'] - first) / FPS:.2f} s  {f['part']}"
        d.rectangle([0, 0, im.width, 18], fill=(0, 0, 0))
        d.text((6, 3), text, fill=(255, 255, 255))
        if f and f["problems"] and f["part"] != "start":
            y = 22
            for p in f["problems"][:4]:
                d.text((6, y), p[:90], fill=(255, 60, 60))
                y += 14
        im.save(os.path.join(folder, name))


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("log")
    ap.add_argument("out")
    ap.add_argument("--frames")
    ap.add_argument("--title", default="")
    ap.add_argument("--fps", type=float, default=60.0, help="the run's fixed step (KHY_FIXED_DT)")
    a = ap.parse_args()
    FPS = a.fps
    fr = parse(a.log)
    if not fr:
        print("no stair trace lines: run with KHY_STAIR_TRACE=1 KHY_ANIM_STATS=1")
        sys.exit(0)
    st = check(fr)
    t = write(fr, st, a.out)
    if a.frames:
        annotate(fr, a.frames, a.title)
    print(f"{a.out}/report.md: squat {t['squat']}, sunk {t['sunk']}, sole {t['sole']}, jump {t['jump']}, verifier {t['verifier']} frames")
