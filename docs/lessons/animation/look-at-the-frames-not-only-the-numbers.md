---
id: animation/look-at-the-frames-not-only-the-numbers
title: "Look at the frames, not only the numbers: a better score hid a leg thrown back"
area: animation
kind: method
status: queued
date: 2026-11-24
tasks: [218]
tags: [verifier, stairs, gait, visual, proof, frames, hip, joints, procedural]
what: "A stair gait change lowered the verifier's twitch count (304 to 180 frames going down) and evened the steps (76% to 82%), yet the trailing leg was held straight back at hip height for several frames: no check covered it, the thigh's 155 degree cone let it pass."
why: "Kees 2026-11-24: numbers passing is not proof; procedural motion must also look right. A checker only sees what it was told to look for."
how: "KHY_VERIFY_DUMP=3 prints each scenario frame's joints; tools/animation/scenario_frames.py draws them as side-view stick figures over the ground (every Nth frame plus every flagged frame, outlined red with the verdict) and a trail of ankles, knees and hips. Look at the before and after sheets and write down what you see before calling a change better. What the eye finds and no check does becomes a check: here MotionVerifier::Limits::hipExtend (thigh no more than 42 degrees behind the trunk's line), with a test that a leg held back at 85 degrees fails and a 20 degree stride passes."
purpose: "Every procedural motion change and every scenario suite: numbers first to find the frames, pictures to judge them, a new check for each thing only the pictures showed."
kees: "do you actually look at the videos you record frame by frame to determine whether or not ... it's actually done or sane or not? ... visually it also needs to look fine"
source: "Kees 2026-11-24 21:28. Hip extension range: Roach & Miles 1991, Normal hip and knee active range of motion, Physical Therapy 71(9) (about 20 degrees)."
settings:
  - name: MotionVerifier::Limits hipExtend
    default: "42"
    range: degrees
    does: how far a thigh may point back behind the pelvis-to-chest line (a person's hip 20-30, the low back adds some; the run start's push-off measures 40)
related: [animation/verify-procedural-motion-frame-by-frame, animation/human-joint-limits, animation/stairs-tread-by-tread-gait]
---

## Lesson

A score is a summary of the checks you thought of. Before calling a
motion change better, look at the frames side by side with the old ones.
Anything wrong that the pictures show and the report doesn't is a missing
check: add it, with a test that a pose made wrong on purpose fails.

## Proof (cloud harness)

Stairs down, walk 1.2 m/s, stair gait following the walk clip's beat two
treads a step: verifier 116 to 68 frames with a violation, but the
contact sheet showed the left thigh horizontal behind the body (frames
172-184). Rolled back. The new hip check flags such a leg (test
MotionVerifier.EachCheckFindsWhatItIsFor: 85 degrees back fails, 20 passes)
and keeps the walk, kerb, carry and run start scenarios clean.
