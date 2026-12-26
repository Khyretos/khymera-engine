---
id: animation/two-treads-a-step-only-where-two-treads-are-a-stride
title: "Two treads a step only where two treads are a stride, not a lunge"
area: animation
kind: fix
status: open
date: 2026-11-30
tasks: [241]
tags: [stairs, stair-gait, run, squat, stairs-proof]
what: "PC stairs proof (Kees's PC, 2026-11-30): running up the stairs still squatted badly, hips down to 0.03 of standing, sitting with one leg stuck forward (13.6 s, 33.9 s, 43.6 s). Cloud: 369 squat frames, most in the run and walk up."
why: "StairGait took two treads a step whenever two risers stayed within maxStepRise. walk_demo's treads are 40 cm deep, so two were a 0.8 m lunge: the foot landed 0.8 m ahead of the standing one, 40 cm up, and the hips dropped to half of standing to reach both."
how: "Settings::maxTwoTreads (0.65 m): two treads a step only where the two together are no deeper; else one a step, timed by maxCadenceSingle. Stairs proof squat 369 to 84, pelvis jumps 197 to 71; every walk and run up 0-1 squat frames except the run after the turn about at the bottom."
purpose: "Steps up a flight are strides a person takes: never a lunge, whatever the treads' depth."
proof: [engine/src/animation/procedural/StairGait.cpp, engine/include/khy/StairGait.h, tests/test_stair_gait.cpp]
source: "stairs proof 2026-11-30 (f776-790 trace: L landed 0.81 m ahead of R, two risers up, pelvis drop 0.26)"
related: [animation/a-turn-about-on-stairs-plans-the-new-way-at-once, animation/a-stair-foot-reaches-from-where-the-body-will-really-be]
---

[theory] until a PC run. Tried first: timing the steps from the body's real pace (eased) plus 0.5 m/s lead instead of the controller's cap (squat 369 to 325, run-up parts mixed): dropped. The test RunUpSkipsTreads now runs on 28 cm treads; RunUpDeepTreadsOneAStep holds the 40 cm case.
