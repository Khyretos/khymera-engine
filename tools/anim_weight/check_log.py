#!/usr/bin/env python3
"""Checks the starter player's weight numbers in a weight tour log (task 121b, 122b).

    tools/anim_weight/check_log.py LOG [--max-inside N] [--max-added N] [--max-slide CM]
        [--max-stance CM] [--max-twitch-frames N] [--max-pick-mm MM] [--max-grab-cm CM]

Reads the last "anim weight at the end" lines (KKE_ANIM_STATS=1) and fails
(exit 1) when a hand or forearm was inside the ledge in more than
--max-inside hang frames (default 5), when the pose pops made after the clip
(IK, layers) are more than --max-added (default 20), or when the mean foot
slide is over --max-slide cm (default 3). Task 122b ("body limits" lines):
fails when the standing foot slides more than --max-stance cm a single step
on average (default 2), when more than --max-twitch-frames frames went past
the twitch limits (default 0), and, when the log has a pick-up, when the
hand's skin went more than --max-pick-mm into the thing (default 6) or took
it more than --max-grab-cm from its grip (default 3). Prints the numbers
either way.
"""
import argparse
import re
import sys


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("log")
    ap.add_argument("--max-inside", type=int, default=5)
    ap.add_argument("--max-added", type=int, default=20)
    ap.add_argument("--max-slide", type=float, default=3.0)
    ap.add_argument("--max-stance", type=float, default=2.0)
    ap.add_argument("--max-twitch-frames", type=int, default=0)
    ap.add_argument("--max-pick-mm", type=float, default=6.0)
    ap.add_argument("--max-grab-cm", type=float, default=3.0)
    a = ap.parse_args()
    with open(a.log, encoding="utf-8", errors="replace") as f:
        text = f.read()
    pops = re.findall(r"anim weight at the end \(.*?foot slide ([0-9.]+) cm mean, ([0-9.]+) cm worst; (\d+) pose pops \((\d+) made after the clip", text)
    hang = re.findall(r"anim weight at the end: hanging (\d+) frames, .*? in (\d+) of them, worst ([0-9.]+) cm \(([^)]*)\)", text)
    if not pops:
        print(f"{a.log}: no 'anim weight at the end' line (was KKE_ANIM_STATS=1 set, did the run finish?)")
        return 1
    slide, worst, total, added = pops[-1]
    print(f"foot slide {slide} cm mean, {worst} cm worst; pose pops {total}, {added} made after the clip")
    bad = []
    if float(slide) > a.max_slide:
        bad.append(f"foot slide {slide} cm > {a.max_slide}")
    if int(added) > a.max_added:
        bad.append(f"{added} pops made after the clip > {a.max_added}")
    if hang:
        frames, inside, cm, part = hang[-1]
        print(f"hanging {frames} frames, hand inside the ledge in {inside}, worst {cm} cm ({part})")
        if int(inside) > a.max_inside:
            bad.append(f"hand inside the ledge in {inside} frames > {a.max_inside}")
    else:
        print("no hang in this log")
    body = re.findall(r"body limits at the end \(.*?\): twitch worst ([0-9.]+) m/s, ([0-9.]+) m/s\^2 \(([^,]*), ([^)]*)\), (\d+) of (\d+) frames past "
                      r"the limits; stance slide ([0-9.]+) cm mean, ([0-9.]+) cm p95, ([0-9.]+) cm worst over (\d+) single steps", text)
    if body:
        speed, accel, joint, when, over, frames, smean, sp95, sworst, steps = body[-1]
        print(f"twitch worst {speed} m/s, {accel} m/s^2 ({joint}, {when}), {over} of {frames} frames past the limits; "
              f"standing foot {smean} cm mean, {sworst} cm worst over {steps} single steps")
        if int(over) > a.max_twitch_frames:
            bad.append(f"{over} frames past the twitch limits > {a.max_twitch_frames}")
        if float(smean) > a.max_stance:
            bad.append(f"standing foot slides {smean} cm a step > {a.max_stance}")
    else:
        print("no 'body limits at the end' line (a log from before task 122b?)")
    pick = re.findall(r"body limits at the end: picking up (\d+) frames, the hand's skin at most ([0-9.]+) mm inside the thing's body, ([0-9.-]+) cm from the grip", text)
    if pick:
        frames, mm, cm = pick[-1]
        print(f"pick-up {frames} frames, the hand {mm} mm inside at most, {cm} cm from the grip when it took it")
        if float(mm) > a.max_pick_mm:
            bad.append(f"the hand {mm} mm inside the thing > {a.max_pick_mm}")
        if float(cm) > a.max_grab_cm:
            bad.append(f"took it {cm} cm from the grip > {a.max_grab_cm}")
    if "stand-in pose" in text:
        bad.append("the log says stand-in poses were used (missing UAL2 or Mixamo files)")
    for b in bad:
        print("FAIL:", b)
    print("OK" if not bad else "FAILED")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
