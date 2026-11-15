---
id: animation/walk-tall-with-a-straight-stance-knee
title: "Walk tall: the stance knee is almost straight and the hips lead"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [122c]
tags: [walk, gait, knee, hips, pelvis-height, procedural]
what: "The procedural walk bent the knees and lowered the body compared with the idle pose."
why: "People push themselves forward on an almost straight leg; a bent-knee walk looks like a crouch and breaks the feeling of weight."
how: "A stand-tall pass after the foot IK raises the pelvis toward its rest height until either leg would pass 97 % of its length (an inverted pendulum: the cap per foot is ankle height + sqrt(R^2 - h^2)), with a soft minimum between the wanted height and both caps so it never snaps; then both legs are solved again to the same feet. It eases up fast (0.05 s half-life) and down faster (0.03 s), and it is turned down by crouch and under a low ceiling."
purpose: "Any walking character: compare pelvis height and stance-knee angle with the idle pose before showing a walk."
kees: "One does not walk with bent knees ... the movement comes from the hips first ... when they start walking they kind of lower themselves, which is obviously not the idea."
source: Kees 2026-11-14 21:50 UTC, on walk_demo after 122b
related: [animation/stance-leg-carries-the-weight, animation/human-joint-limits]
---

## What Kees saw

In the idle pose the character stands correctly; as soon as it walks it
drops lower and walks on bent knees.

## How to check it

Measure the pelvis height while walking against idle (should stay within a
couple of centimetres) and the stance knee angle at mid-stance (near
straight).

## Lesson

Walk from the hips on a nearly straight stance leg, at idle height. Lower
the body only when the space asks for it.

## Settings

- `KKE_STAND_TALL` (default `KKE_ANIM_WEIGHT`, 0 or 1): the stand-tall pass.
- `CharacterIk::Settings::tall`: `reach` 0.97 (share of leg length; 0.98
  added twitches), `maxRaise` 0.12 m, `maxDrop` 0.08 m, `riseHalfLife`
  0.05 s, `dropHalfLife` 0.03 s, `soften` 0.02 m, `slack` 0.05 m (lift
  allowed for a foot about to leave the ground), `standIn` 10/s.

## Proof (cloud harness, tests/test_gait.cpp, 1.6 m/s walk)

| Ground | Pelvis below idle | Stance knee at mid-stance |
|---|---|---|
| flat | 4.4 cm -> -1.1 cm (above) | 126 -> 152 degrees |
| slope | 17.5 -> 2.8 cm | 96 -> 147 degrees |
| stairs | 13.8 -> 1.4 cm | 102 -> 143 degrees |

Videos: showcase/3d-gameplay/task122c/ (PC run).

## Watch out

A taller body brings the leg closer to straight, where small foot moves
turn into big knee moves: the twitch meter counts more frames over the
limit: at reach 0.98 the harness counted flat 2 -> 18 frames and stairs
45 -> 67; at 0.97 with slack 0.05 it is flat 2 -> 1, slope 3 -> 8, stairs
45 -> 58, for 4 degrees less knee. Keep `reach` at 0.97.

## Soucouyant result (2026-11-15)

Merged with 122c on soucouyant (PC batch 16, HEAD 666cfb8f, 2998 pass, 0 warnings). 122c landed in part: the checks that still failed on soucouyant went on to 122d, so look there before calling this fully solved.
