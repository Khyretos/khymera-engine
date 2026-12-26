---
id: animation/stairs-feet-handed-over-in-the-air
title: "Stairs: hand the feet over in the air, measure the feet that are drawn"
area: animation
kind: fix
status: merged
date: 2026-11-16
tasks: [122i]
tags: [stairs, foot slide, foot lock, meters, check_log, heel roll, knee]
what: "After 122i the PC check_log failed the stairs parts on slide, standing foot, soles, pelvis and knee. The meters took planted from the clip while the stair gait drew the feet, and entering/leaving the stairs mixed a planted stair foot with a moving clip foot; the heel roll slid the ball 3-5 cm."
why: "A foot that slides while it carries the body is the first thing a player sees as fake, and a meter that measures the wrong foot hides it or invents it."
how: "CharacterIk::footDown/footStepping answer from the stair gait for a foot it owns (stairFootWeight > 0.5), so GaitMeter and the slide meter read the drawn feet. Each foot has its own stair weight that only moves while that foot is in the air (rate 1 / (0.6 x the swing)), so a planted foot never changes hands; StairGait::holdWeight keeps the gait alive until both feet are handed back. The heel roll pivots on the ball (the ankle target moves by the rolled ball offset), landings sit on the ground under the sole's middle when heel..toe is one surface, stairStandReach 0.985 and a rise half-life of 0.12 s straighten the walk-up knee, and the stair pace is walk 1.2 / run 1.9 / sprint 2.4 m/s up, 1.1 / 1.3 / 1.8 down."
purpose: "Any procedural foot system that takes the feet from a clip for a while (stairs, ladders, ledges): hand over in the air and let the meters ask the system that draws the foot."
settings:
  - name: "CharacterIk stairStandReach"
    default: "0.985"
    range: "0.94 to 0.99"
    does: "how straight the standing leg gets on stairs (knee angle)"
  - name: "CharacterIk stairRiseHalfLife"
    default: "0.12 s"
    range: "0.08 to 0.2"
    does: "how fast the hips follow the leg up"
  - name: "StairGait::Settings cadence"
    default: "2.6 steps/s"
    range: "2.0 to 3.0"
    does: "steps a second at the stair pace"
proof: []
---

## What happened

PC run of 122i (merged at 7e100f79): check_log failed walk and run, up and down, on slide, standing-foot slide, soles,
pelvis and knee; run up also on pose pops.

## The fix

engine/src/animation/procedural/CharacterIk.cpp (per-foot stair weight, ball pivot, meters), engine/src/animation/procedural/StairGait.cpp (hold weight, landing
on the sole's ground, down body timing), games/template/animation/PlayerModule.cpp (stair pace).

Cloud (lavapipe, KHY_FIXED_DT=60, record_122d stair parts): walk up passes every meter (slide 2.59, standing 1.07,
pelvis -0.2 cm, knee 152.5, soles 2.6 mm, pops 12). Walk down and run down pass slide, standing foot, soles and pops
but stay under on pelvis (3.6 / 4.8 cm) and knee (138 / 130): going down a person lowers the body on a bent standing
knee, so the walking-on-flat thresholds read that as a fault. Run up (two treads a step) still fails slide 3.5 cm and
standing 4.5 cm: the clip's foot lock holds a foot behind once the gait hands it back at the top. Resetting the lock on
the hand-back did not change it; disabling the lock while the gait owns the foot made the down parts worse.

## How to check it

`TAG=122i PARTS="stairwalk stairrun" tools/anim_weight/record_122d.sh build-release/bin OUT` then
`python3 tools/anim_weight/check_log.py` on each part's log.

## Lesson

When a procedural system takes a foot from the clip, change hands only while that foot is in the air, and make every
meter ask the system that actually draws the foot whether it is planted.
