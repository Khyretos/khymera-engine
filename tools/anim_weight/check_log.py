#!/usr/bin/env python3
"""Checks the starter player's weight numbers in a weight tour log (task 121b, 122b).

    tools/anim_weight/check_log.py LOG [--max-inside N] [--max-added N] [--max-slide CM]
        [--max-stance CM] [--max-twitch-frames N] [--max-pick-mm MM] [--max-grab-cm CM]
        [--max-pelvis-low CM] [--min-knee DEG] [--max-sole-gap MM] [--max-hang-inside CM]
        [--max-carry-mm MM] [--max-crawl-slide CM] [--max-crawl-speed MS]
        [--max-held-slide CM]

Reads the last "anim weight at the end" lines (KHY_ANIM_STATS=1) and fails
(exit 1) when a hand or forearm was inside the ledge in more than
--max-inside hang frames (default 5), when the pose pops made after the clip
(IK, layers) are more than --max-added (default 20), or when the mean foot
slide is over --max-slide cm (default 3). Task 122b ("body limits" lines):
fails when the standing foot slides more than --max-stance cm a single step
on average (default 2), when more than --max-twitch-frames frames went past
the twitch limits (default 0), and, when the log has a pick-up, when the
hand's skin went more than --max-pick-mm into the thing (default 6) or took
it more than --max-grab-cm from its grip (default 3). Prints the numbers
either way. Task 122c ("gait", "hang fit" and "carry clear" lines): fails
when walking puts the pelvis more than --max-pelvis-low cm under the idle's
on average (default 2), the standing knee at mid-stance is under --min-knee
degrees on average (default 150), the standing soles float more than
--max-sole-gap mm on average (default 5), the hanging body is more than
--max-hang-inside cm in the wall or a shoulder past its reach (default 1),
or the carried thing goes more than --max-carry-mm into the body (default 5).
Task 122g ("crawl" lines): the crawl is not walking. Its hands and knees are
checked on their own: fails when a planted hand or knee slides more than
--max-crawl-slide cm a phase on average (default 3), or a limb moves faster
than --max-crawl-speed m/s (default 6; a person's hand is at most about 5).
G731 ("foot lock phases" line): prints where the foot slide happens (taking
hold, held, letting go, no hold, in cm a plant) and the worst plants (when,
how long, the slide in each part, the biggest one-frame jump); fails only
with --max-held-slide, when a held foot slides more than that many cm a plant.
"""
import argparse
import re
import sys


PHASES = re.compile(r"foot lock phases at the end: (\d+) plants; cm a plant: taking hold ([0-9.]+), held ([0-9.]+), letting go ([0-9.]+), "
                    r"no hold ([0-9.]+) \(most: ([^)]*)\); biggest one-frame jump ([0-9.]+) cm; worst plants:(.*)")


def phase_lines(text: str) -> list:
    """Every "foot lock phases at the end" line (G731, FootLockTrace::report) as a dict: plants, the cm a plant of each
    part of the lock, the part with the most ("most"), the biggest one-frame jump and the worst plants (one string each)."""
    out = []
    for m in PHASES.finditer(text):
        plants, take, held, letgo, nohold, most, jump, worst = m.groups()
        worst = worst.strip()
        out.append({"plants": int(plants), "taking hold": float(take), "held": float(held), "letting go": float(letgo),
                    "no hold": float(nohold), "most": most, "jump": float(jump),
                    "worst": [] if worst in ("", "-") else [w.strip() for w in worst.split(";")]})
    return out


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
    ap.add_argument("--max-pelvis-low", type=float, default=2.0)
    ap.add_argument("--min-knee", type=float, default=150.0)
    ap.add_argument("--max-sole-gap", type=float, default=5.0)
    ap.add_argument("--max-hang-inside", type=float, default=1.0)
    ap.add_argument("--max-carry-mm", type=float, default=5.0)
    ap.add_argument("--max-crawl-slide", type=float, default=3.0)
    ap.add_argument("--max-crawl-speed", type=float, default=6.0)
    ap.add_argument("--max-held-slide", type=float, default=None)
    a = ap.parse_args()
    with open(a.log, encoding="utf-8", errors="replace") as f:
        text = f.read()
    pops = re.findall(r"anim weight at the end \(.*?foot slide ([0-9.]+) cm mean, ([0-9.]+) cm worst; (\d+) pose pops \((\d+) made after the clip", text)
    hang = re.findall(r"anim weight at the end: hanging (\d+) frames, .*? in (\d+) of them, worst ([0-9.]+) cm \(([^)]*)\)", text)
    if not pops:
        print(f"{a.log}: no 'anim weight at the end' line (was KHY_ANIM_STATS=1 set, did the run finish?)")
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
    gait = re.findall(r"gait at the end \(.*?\): (\d+) walking frames, the pelvis ([0-9.-]+) cm lower than standing \(worst ([0-9.-]+)\), the standing knee "
                      r"([0-9.]+) degrees at mid-stance \(most bent ([0-9.]+), (\d+) frames\), standing soles ([0-9.-]+) mm off the ground \(p95 ([0-9.-]+)", text)
    if gait:
        frames, low, lowWorst, knee, kneeMin, mid, gap, gap95 = gait[-1]
        print(f"walking {frames} frames: the pelvis {low} cm under the idle's (worst {lowWorst}), the standing knee {knee} degrees (most bent {kneeMin}), "
              f"soles {gap} mm off the ground (p95 {gap95})")
        if int(frames) > 0:
            if float(low) > a.max_pelvis_low:
                bad.append(f"the pelvis {low} cm lower than standing > {a.max_pelvis_low}")
            if int(mid) > 0 and float(knee) < a.min_knee:
                bad.append(f"the standing knee {knee} degrees < {a.min_knee}")
            if float(gap) > a.max_sole_gap:
                bad.append(f"the soles {gap} mm off the ground > {a.max_sole_gap}")
    hangFit = re.findall(r"hang fit at the end \((on|off)\): the body ([0-9.]+) cm in the wall at worst \(([0-9.]+) as the clip has it\), a shoulder ([0-9.]+) cm past "
                         r"the arm's reach \(([0-9.]+)\)", text)
    if hangFit:
        on, inside, insideClip, over, overClip = hangFit[-1]
        print(f"hang fit {on}: the body {inside} cm in the wall (the clip {insideClip}), a shoulder {over} cm past its reach (the clip {overClip})")
        if float(inside) > a.max_hang_inside or float(over) > a.max_hang_inside:
            bad.append(f"hanging: {inside} cm in the wall, {over} cm past the reach > {a.max_hang_inside}")
    carry = re.findall(r"carry clear at the end \((on|off)\): carrying (\d+) frames, the carried thing over 5 mm inside the body in (\d+) of them, ([0-9.]+) mm", text)
    if carry:
        on, frames, inside, mm = carry[-1]
        print(f"carry clear {on}: {frames} frames carrying, {inside} with it over 5 mm in the body, {mm} mm at worst")
        if float(mm) > a.max_carry_mm:
            bad.append(f"the carried thing {mm} mm in the body > {a.max_carry_mm}")
    crawl = re.findall(r"crawl at the end: (\d+) frames on hands and knees, (\d+) planted hand/knee phases, sliding ([0-9.]+) cm a phase on average "
                       r"\(([0-9.]+) worst\); limbs at most ([0-9.]+) m/s, ([0-9.]+) m/s\^2, (\d+) frames past", text)
    if crawl:
        frames, phases, cslide, cworst, cspeed, caccel, cover = crawl[-1]
        print(f"crawling {frames} frames (not counted as walking): {phases} planted hand/knee phases sliding {cslide} cm on average "
              f"({cworst} worst), limbs at most {cspeed} m/s, {caccel} m/s^2, {cover} frames past the twitch limits")
        if int(phases) > 0 and float(cslide) > a.max_crawl_slide:
            bad.append(f"crawling: a planted hand or knee slides {cslide} cm a phase > {a.max_crawl_slide}")
        if float(cspeed) > a.max_crawl_speed:
            bad.append(f"crawling: a limb at {cspeed} m/s > {a.max_crawl_speed}")
    phases = phase_lines(text)
    if phases:
        last = phases[-1]
        print(f"foot lock phases: {last['plants']} plants, cm a plant: taking hold {last['taking hold']}, held {last['held']}, "
              f"letting go {last['letting go']}, no hold {last['no hold']} (most: {last['most']}); biggest one-frame jump {last['jump']} cm")
        for plant in last["worst"]:
            print(f"  worst plant: {plant}")
        if a.max_held_slide is not None and last["held"] > a.max_held_slide:
            bad.append(f"a held foot slides {last['held']} cm a plant > {a.max_held_slide}")
    else:
        print("no 'foot lock phases at the end' line (a log from before G731?)")
    if "stand-in pose" in text:
        bad.append("the log says stand-in poses were used (missing UAL2 or Mixamo files)")
    for b in bad:
        print("FAIL:", b)
    print("OK" if not bad else "FAILED")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
