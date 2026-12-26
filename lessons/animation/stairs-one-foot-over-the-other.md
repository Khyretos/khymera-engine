---
id: animation/stairs-one-foot-over-the-other
title: "Stairs: one foot over the other, the trailing leg lifts to clear the step"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122c]
tags: [stairs, steps, gait, knee, clearance]
what: "On stairs the character stepped like a small child: one foot up, then the other foot onto the same step, and the trailing leg did not lift over the step."
why: "Adults climb stairs alternating feet, one step per stride, lifting each foot just high enough to clear the next step; anything else looks wrong at once."
how: "Most of the child-like look came from the foot landing on air and the body sinking: the look-ahead step is only kept while the foot rises, and when only the toe tip would rest on the next riser the foot backs off from that edge (bisect between ball and toe, toeBackOff 0.12 m) instead of rising onto it. With stand tall on, the stance knee stays straight. A per-tread foothold fit was tried and removed: it made the gaps worse (198 mm p95) and saw slopes as edges."
purpose: "Any stairs, kerbs or ledges a character walks up or down."
kees: "They put one step forward and then a step forward with their main leg and then a little step forward with the other leg ... it does not try to go over the stairs with the hind leg ... these knees are too flexible."
source: Kees 2026-11-14 21:50 UTC, on walk_demo after 122b
related: [animation/walk-tall-with-a-straight-stance-knee, animation/human-joint-limits]
---

## Lesson

Climb stairs foot over foot, one step per stride, and lift the trailing
leg clear of the step edge.

## Proof (cloud harness, 0.4 m treads)

Plants per tread alternate (1 0 1 1 0 1 ...): the feet go one over the
other and never two on the same tread. Stance knee 102 -> 143 degrees,
sole gap 139 -> 13 mm mean, 274 -> 45 mm p95. Stairs video:
showcase/3d-gameplay/task122c/122c-stairs-side-by-side.mp4.

## Soucouyant result (2026-11-15)

Merged with 122c on soucouyant (PC batch 16, HEAD 666cfb8f, 2998 pass, 0 warnings). 122c landed in part: the checks that still failed on soucouyant went on to 122d, so look there before calling this fully solved.
