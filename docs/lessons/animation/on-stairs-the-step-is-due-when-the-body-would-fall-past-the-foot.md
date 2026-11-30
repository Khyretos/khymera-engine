---
id: animation/on-stairs-the-step-is-due-when-the-body-would-fall-past-the-foot
title: On stairs the body's momentum calls the step, and the landing is chosen once at lift-off
area: animation
kind: method
status: open
date: 2026-11-29
tasks: [122]
tags: [stairs, stair-gait, capture-point, intent, legs-lead, stairs-proof]
what: "Kees 2026-11-29: the stair gait held the feet planted and dragged them after the body. The body's weight shift and momentum should lead and call each step; the swing leg lifts first, then finds its tread within reach and plants; at least one leg can always hold the body straight."
why: "A step timed only to the body's planned stride came late when the body sped up, so the body passed its standing foot and the hips sat down to reach back."
how: "StairGait::planStep: a step is also due once the capture point (speed x sqrt(hip height / g), Pratt et al. 2006) reaches captureMargin past the standing foot (-0.3 m: at 0.05 m short of it, the motion suite's walk up sat the hips down; 541 squat frames on the proof but red tests, 868 with every test green). The swing lifts before it travels (the foot goes up first, then along). The player's intent (stick x pace, PlayerBody::setIntent) sets the walk direction and keeps the pace from falling under it. Tried and dropped, measured on the stairs proof: choosing the landing again every frame until the foot was up at stepping height (877 squat frames with it, 541 without: the front foot landed two treads ahead walking up); taking the pace from the intent alone instead of the larger of intent and the capsule (1854)."
source: "Pratt, Carff, Drakunov, Goswami, Capture Point: A Step toward Humanoid Push Recovery (Humanoids 2006); stairs proof runs 2026-11-29 (tools/anim_weight/stairs_proof.sh)"
---

[theory] until a PC run. The capture point is a check and an aim, never a pull on the feet: the feet move first and the body follows.
