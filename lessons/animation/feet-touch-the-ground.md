---
id: animation/feet-touch-the-ground
title: "Feet touch the ground, never float above it"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122c, 133h, 122d]
tags: [feet, ground, contact, floating, ik]
what: "The walking character looked like it floated above the surface instead of standing on it."
why: "A character that hovers has no weight; Kees has raised floating feet before."
how: "Four causes, four fixes: (1) the foot lock held the ball at heel-strike height for the whole stance: the lock now follows the clip foot down (followDown); (2) on slopes the foot stood on the ground under its toe: the floor is the plane under the ball, the heel or toe only count as a step (slopePlane); (3) a look-ahead step kept for the whole swing landed the foot on air: it only counts while the foot still rises (lookAheadUntilDown); (4) the sole snaps the last 3 cm down onto the ground (soleSnap); (5, task 122d, still floating on stairs) a foot landing across a stair's edge, the ball on the tread and the heel over the step below, stood on air: it moves forward up to 22 cm until the whole foot is on the ball's tread, faded in as it comes down so the lock takes hold there (heelOnTread), and the pelvis coming back up after the trailing foot leaves the lower stair speeds up at most 20 m/s^2 (pelvisRiseAccel; it shot up 4 cm a frame, every joint at 140-200 m/s^2). Measure the drawn sole, not the ankle bone."
purpose: "Before showing any character on the ground, check the gap between the drawn sole and the surface close up."
kees: "it feels like the character is floating. He is not flat on the surface ... instead of actually touching the ground, or a little bit inside of it to make it seem like they're actually on the ground."
source: Kees 2026-11-14 21:50 UTC; earlier the dungeon floor (133h); stairs again 2026-11-15 04:42 ("When walking on the stairs, I can clearly see it floating")
related: [feel/no-clipping, world/place-by-the-part-that-matters]
---

## Lesson

The sole sits on the ground, flush or slightly in it. A visible gap reads
as floating, a deep overlap as clipping; aim between the two.

## Settings

- `KHY_FEET_FLUSH` (default `KHY_ANIM_WEIGHT`, 0 or 1): turns on all of
  `FootLock::followDown`, `FootPlacer::Settings::slopePlane`,
  `lookAheadUntilDown`, `toeBackOff` 0.12 m, `soleSnap` 0.03 m and (122d)
  `heelOnTread` 0.22 m and `pelvisRiseAccel` 20 m/s^2.

## Proof (cloud harness, tests/test_gait.cpp)

Standing sole gap, mean: flat 65 -> 1 mm, slope 170 -> 4 mm, stairs
139 -> 13 mm (122c) -> 8.5 mm (122d; p95 45 -> 34 mm). Frames a standing
foot lies flat across a stair's edge: 14 (122c) -> 7 (122d); frames where
the whole body jolts (pelvis, chest, head, arms past the twitch limits) 6 -> 4.
The leg-only twitch frames on stairs went 58 -> 64 (the swing foot lifting
onto the steps; the test allows the old walk's 45 + 20). The gait line of `KHY_ANIM_STATS=1` reports the same for
the demo ("standing soles X mm off the ground").

## Soucouyant result (2026-11-15)

Merged with 122c on soucouyant (PC batch 16, HEAD 666cfb8f, 2998 pass, 0 warnings). 122c landed in part: the checks that still failed on soucouyant went on to 122d, so look there before calling this fully solved.
