---
id: animation/steep-stairs-step-one-tread-at-a-time
title: Every flight gets the stair gait, steep risers one tread a step, never the clip going up
area: animation
kind: fix
status: open
date: 2026-11-29
tasks: [122]
tags: [stairs, stair-gait, sprint, run, clipping, lunge, starter]
purpose: Feet stand on the treads (never through them) at a walk, a run and a sprint, and the body stays over its feet instead of lunging.
what: "Kees on the web demo (starter, 25 cm risers): the feet clip through the steps, he struggles up them sprinting, the body sits back between two treads. Traced: the stair gait never came on there; the clip feet went 18-24 cm into the steps."
why: "(1) The ground ahead is sampled to lookAhead; the last tread it reached, cut off there, was read as the flight's tread depth (0.18 m), which put the pace the gait can follow at 1.3 m/s, so a 1.6 m/s walk was taken for a jog and handed to the clip's legs. (2) Up a flight a jog was always the clip's legs (2026-11-25), and they run through risers. (3) Two 25 cm risers a step is a 50 cm lunge: the hips sit low behind the front foot."
how: StairGait reads the flight's depth from whole treads only; up a flight it always steps (the jog hand-off is for going down only) and the controller holds the pace to speedLimit; maxStepRise 0.4 m (two treads a step only where two risers fit in it, else one, at up to maxCadenceSingle 4.4 steps a second); a step up is timed for the pace kept on the flight (not the run it came in at); flat steps before the flight at most maxFlatStep 0.6 m.
source: tests/test_stair_gait.cpp TheStarterStairsAreWalkedTreadByTreadAtEveryPace; the starter game traced with KHY_STAIR_TRACE=1 + tools/anim_weight/stair_trace.py --z0 -1.8 --depth 0.4 --rise 0.25 --count 8
---

Toes in the steps (deepest, starter stairs, real game): walk 23.9 -> 0 cm, run 18.2 -> 0, sprint 23.9 -> 0.
Pace up the flight: about 1.6 m/s at every pace (the legs' limit, one tread a step), no stalls in the feet.
Still open: the capsule (Jolt's stair step) slows at each riser (0.6-0.7 m/s for a few frames); the drawn
body is eased over it.
