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
how: "CharacterIk, standing (0.25 s under 0.5 m/s): a held foot steps round once the hips turned FootLock::turnStep (25 degrees) over it, only while the other is down and not stepping; turnTo keeps the hips within TurnOrder::overFeet (30; 40 until G272) of the held feet, at no more than standingSpeed (300 deg/s), the facing counted on round and round (half a turn ahead, the short way flipped the hips). Round 2 (walking, W A S D tapped or the stick spun): the body went sideways over a held foot and it ended under the other leg; now a held foot past the hips' middle and FootLock::crossRelease (10 cm) further over than the clip steps out, and steps and glides keep stepAround (5 cm) on their own side. Hip-rate or hip-clamp limits did nothing (tested). Round 3 (the PC tape still scissored at a walk and a run): the unit test never reproduced it, the real KD run on the build thread's tape did. Measured there: every key change carried the hips about 0.24 m sideways over a planted foot, the stance going 0.07 to 0.42 m wide (the clip: 0.16), so the legs looked crossed and knocking. Now, going faster than 0.8 m/s, a held foot keeps within FootLock::sideSlack (5 cm) of the clip's foot side to side (the hold point slides with the body; the lock is there for forward skating). Stepping instead (a wide-release step, a slide cap, a per-hold limit, gating on the turn) left the stance 0.4-0.6 m wide: tested and dropped. Tape stance 0.095-0.245 m walking, 0.07-0.24 m running; twitch frames 86 to 41; the unit test now reproduces the splay without it (0.51-0.68 m on 9 key orders) and holds 0.22-0.29 m with it. Cost: a 180-degree reverse at a run slides a planted foot up to 24 cm sideways (12 before). The motion verifier got a crossed-legs kind (knees or ankles over the hips' middle, knees knocking, a knee pointing in). [theory] until a PC look."
purpose: "Any turn on the spot: the upper body may lead, the feet decide how fast the hips follow."
proof: [tests/test_animation_weight.cpp, engine/src/animation/procedural/CharacterIk.cpp]
source: "TASKS G119 (Kees 2026-11-26 18:47 and 18:48 NL; round 2 2026-11-28 12:44 NL)"
related: [animation/a-jump-winds-up-first]
---

## How to check it

`khy_tests --gtest_filter=AnimationWeight.AFastSpinStepsRoundWithoutCrossingTheLegs` (a full turn in 0.4 s: the left
foot stays at least 14 cm to the hips' left, one foot steps at a time, the body catches up) and
`AnimationWeight.FastTurnsWhileWalkingStepRoundWithoutCrossingTheLegs` (Locomotion's own turn rates, a key every 0.15 s then
the stick spun: 43 cm crossed before, never now; 9 key orders, the stance never wider than 0.30 m). The PC tape itself:
`KHY_INPUT_PLAYBACK=g119-walk.tape KHY_FIXED_DT=60 KHY_VERIFY_MOTION=1` on Kreative Destruction; the report lists any "crossed legs" frame. On the PC: flick the stick
round in the Destruction demo and look at the feet.

## Lesson

Let the facing be fast and the body honest: limit the hips by the feet, not the stick. And reproduce the person's
exact input in the real game before trusting a unit test: the test had the right turns but not the real stance.
