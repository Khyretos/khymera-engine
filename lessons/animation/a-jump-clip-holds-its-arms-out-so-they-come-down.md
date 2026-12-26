---
id: animation/a-jump-clip-holds-its-arms-out-so-they-come-down
title: "The mannequin's jump clips hold the arms out: they are turned down in the air"
area: animation
kind: fix
status: queued
date: 2026-11-26
tasks: [G108, 241]
tags: [jump, arms, t-pose, player-control, ual]
what: "G108: a Player control character jumped with its arms straight out (a T-pose in the air). Measured: UAL 1's Jump_Start ends and Jump_Loop holds each hand 0.48 m out from the shoulder, level with it. The starter and Destruction players play the same clips; Chaos Buddies already lowered them in its own PlayerBody."
why: "Arms out stiff in the air read as a broken rig, not a jump."
how: "khy/JumpArms.h lowerArmsInAir: each upper arm turns down about the body's forward axis until the hand is at least 52 degrees below the shoulder (Chaos Buddies' 38 degrees from hanging down); the elbow and wrist stay as the clip has them; an arm already lower is left. Player control eases it in while off the ground (a pose modifier), the template and Destruction PlayerBody in the air outside a stair hop. [theory] until a PC film."
purpose: "When a borrowed clip's pose is wrong in one part, correct that part after the clip instead of dropping the clip."
proof: [tests/test_anim_rig.cpp, engine/src/animation/procedural/JumpArms.cpp, engine/src/modules/ScriptPrefabBodies.cpp]
source: "TASKS G108 (hand-off uuid-nodes.md: hero jump arms still out)"
related: [animation/a-jump-winds-up-first]
---

## How to check it

`khy_tests --gtest_filter=AnimRig.TheJumpClipsArmsComeDownInTheAir`; on the PC, jump with the starter's Player control
hero (task234/g108-animate-proof) and look at the frames in the air: arms down and out, never level.

## Lesson

Measure the clip before blaming the code: here the "T-pose" was the clip itself.
