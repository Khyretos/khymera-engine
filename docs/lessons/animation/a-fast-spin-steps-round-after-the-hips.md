---
id: animation/a-fast-spin-steps-round-after-the-hips
title: "A fast spin: the hips turn first, the feet step round after, never crossed"
area: animation
kind: fix
status: queued
date: 2026-11-26
tasks: [G119]
tags: [turn, spin, feet, balance, foot-lock, stick-flick]
what: "Kees (Destruction demo, PC and Android): spinning fast, the legs crossed and stayed behind. The held feet only stepped once the clip's foot was 20 cm from the held spot, about half a turn for a foot under the body; meanwhile the hips spun over them, and both feet could step at once."
why: "Like GTA or Assassin's Creed the facing may follow a stick flick at once, but the body must stay grounded: steps at a person's pace, a foot always under it."
how: "CharacterIk, standing (0.25 s under 0.5 m/s): a held foot steps round once the hips turned FootLock::turnStep (25 degrees) over it, only while the other is down and not stepping; turnTo keeps the hips within TurnOrder::overFeet (40) of the held feet, at no more than standingSpeed (300 deg/s), the facing counted on round and round (half a turn ahead, the short way flipped the hips). Round 2 (walking, W A S D tapped or the stick spun): the body went sideways over a held foot and it ended under the other leg; now a held foot past the hips' middle and FootLock::crossRelease (10 cm) further over than the clip steps out, and steps and glides keep stepAround (5 cm) on their own side. Hip-rate or hip-clamp limits did nothing (tested). [theory] until a PC film."
purpose: "Any turn on the spot: the upper body may lead, the feet decide how fast the hips follow."
proof: [tests/test_animation_weight.cpp, engine/src/animation/procedural/CharacterIk.cpp]
source: "TASKS G119 (Kees 2026-11-26 18:47 and 18:48 NL; round 2 2026-11-28 12:44 NL)"
related: [animation/a-jump-winds-up-first]
---

## How to check it

`kke_tests --gtest_filter=AnimationWeight.AFastSpinStepsRoundWithoutCrossingTheLegs` (a full turn in 0.4 s: the left
foot stays at least 14 cm to the hips' left, one foot steps at a time, the body catches up) and
`AnimationWeight.FastTurnsWhileWalkingStepRoundWithoutCrossingTheLegs` (Locomotion's own turn rates, a key every 0.15 s then
the stick spun: 43 cm crossed before, never now). On the PC: flick the stick
round in the Destruction demo and look at the feet.

## Lesson

Let the facing be fast and the body honest: limit the hips by the feet, not the stick.
