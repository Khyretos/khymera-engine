---
id: animation/stance-leg-carries-the-weight
title: The stance leg carries the weight and stays planted
area: animation
kind: fix
status: merged
date: 2026-11-14
tasks: [122b, 121]
tags: [foot slide, stance, stride, playback rate, weight, planted feet]
what: Feet dragged over the ground on the walking tour. The stance leg must carry the weight and stay planted while the body is pushed from it.
why: Sliding feet are the main reason animations feel weightless, which Kees named as the animation priority.
how: "The UAL walk stride is 0.98 m/s but the controller walked at 1.6 m/s: match the clip's playback rate to the ground speed, lock the ball of the foot, transfer the weight and push the body from the stance foot."
purpose: Every walking character matches clip speed to ground speed; never let the controller outrun the clip.
source: Kees 2026-11-14 17:31 (body limits rule)
settings:
  - name: KKE_STRIDE_MATCH
    default: 1
    range: 0 or 1
    does: plays the walk clip at the rate that matches the ground speed
  - name: KKE_STANCE_PUSH
    default: 1
    range: 0 or 1
    does: pushes the body from the planted stance foot
proof: [showcase/3d-gameplay/task122b/]
related: [animation/real-weight-starts-stops-and-planted-feet, animation/human-joint-limits]
---

## Open

The jog stride is 5.9 m/s against a 3.6 m/s run: still to fix.

## Measure

`clipStrideSpeed` gives a clip's stride speed; `StanceSlideMeter` reports how far a planted foot slid.

## Soucouyant result (2026-11-14)

Stance foot slide 38 cm -> 0.2 cm over the walking tour (merged at df8010cd).
The run stride still does not match the ground speed (task 122c).
