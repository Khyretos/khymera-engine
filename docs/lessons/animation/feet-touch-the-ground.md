---
id: animation/feet-touch-the-ground
title: "Feet touch the ground, never float above it"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122c, 133h]
tags: [feet, ground, contact, floating, ik]
what: "The walking character looked like it floated above the surface instead of standing on it."
why: "A character that hovers has no weight; Kees has raised floating feet before."
how: "Four causes, four fixes: (1) the foot lock held the ball at heel-strike height for the whole stance: the lock now follows the clip foot down (followDown); (2) on slopes the foot stood on the ground under its toe: the floor is the plane under the ball, the heel or toe only count as a step (slopePlane); (3) a look-ahead step kept for the whole swing landed the foot on air: it only counts while the foot still rises (lookAheadUntilDown); (4) the sole snaps the last 3 cm down onto the ground (soleSnap). Measure the drawn sole, not the ankle bone."
purpose: "Before showing any character on the ground, check the gap between the drawn sole and the surface close up."
kees: "it feels like the character is floating. He is not flat on the surface ... instead of actually touching the ground, or a little bit inside of it to make it seem like they're actually on the ground."
source: Kees 2026-11-14 21:50 UTC; earlier the dungeon floor (133h)
related: [feel/no-clipping, world/place-by-the-part-that-matters]
---

## Lesson

The sole sits on the ground, flush or slightly in it. A visible gap reads
as floating, a deep overlap as clipping; aim between the two.

## Settings

- `KKE_FEET_FLUSH` (default `KKE_ANIM_WEIGHT`, 0 or 1): turns on all of
  `FootLock::followDown`, `FootPlacer::Settings::slopePlane`,
  `lookAheadUntilDown`, `toeBackOff` 0.12 m and `soleSnap` 0.03 m.

## Proof (cloud harness, tests/test_gait.cpp)

Standing sole gap, mean: flat 65 -> 1 mm, slope 170 -> 4 mm, stairs
139 -> 13 mm. The gait line of `KKE_ANIM_STATS=1` reports the same for
the demo ("standing soles X mm off the ground").

## Soucouyant result (2026-11-15)

Merged with 122c on soucouyant (PC batch 16, HEAD 666cfb8f, 2998 pass, 0 warnings). 122c landed in part: the checks that still failed on soucouyant went on to 122d, so look there before calling this fully solved.
