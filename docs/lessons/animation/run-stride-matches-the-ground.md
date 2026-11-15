---
id: animation/run-stride-matches-the-ground
title: "The run's stride matches the ground: slow the clip a little, shorten the steps"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122c]
tags: [run, jog, stride, playback rate, stride warping, foot slide]
what: "The UAL jog covers 5.9 m/s of ground but the player runs at 3.6 m/s, so the feet slid forward on every run step."
why: "Playing the jog at 61 % speed would fix the slide but makes the run look like slow motion; leaving it at full speed makes the feet skate."
how: "Split the difference: play the clip no slower than 80 % (rate = max(0.8, ground / stride)) and shorten each step for the rest (stride warp = ground / (stride x rate), clamped to 0.6..1): scale each foot's offset along the direction of travel about the pelvis, before the foot IK. 3.6 / 5.9 = 0.61 gives rate 0.8 and steps 76 % as long. (The stride warping idea from Epic's Paragon locomotion talks, GDC 2016; reimplemented, no code copied.)"
purpose: "Any locomotion clip whose stride doesn't match the speed the controller moves at."
source: PC run of 122b (run stride does not match)
settings:
  - name: KKE_STRIDE_WARP
    default: KKE_ANIM_WEIGHT (1)
    range: 0 or 1
    does: shortens the run's steps instead of slowing the clip below 80 %
proof: [showcase/3d-gameplay/task122c/]
related: [animation/stance-leg-carries-the-weight]
---

## Measure

Without the foot lock the warp does what it should (cloud harness, the jog
at 3.6 m/s): the standing ball slides 14.7 cm a step at rate 0.8 alone,
5.0 cm with the warp, the same as playing the clip at the full 61 %
(4.8 cm). With the foot lock on, the held foot doesn't move and the
"stance slide" of the body limits line stays at about 7 cm a step with or
without the warp: that is one frame of the body's travel at 3.6 m/s
(6 cm) where the meter starts and ends a stance, not a slide. The warp
still matters there: the clip's foot ends up nearer the held one, so the
let-go glide is shorter, and the knees stay straighter (walk_demo run
tour: 94 -> 71 frames past the twitch limits, stance knee 76 -> 119
degrees, with stand tall).

## Soucouyant result (2026-11-15)

Merged with 122c on soucouyant (PC batch 16, HEAD 666cfb8f, 2998 pass, 0 warnings). 122c landed in part: the checks that still failed on soucouyant went on to 122d, so look there before calling this fully solved.
