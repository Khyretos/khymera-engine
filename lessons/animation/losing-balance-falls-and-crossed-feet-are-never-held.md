---
id: animation/losing-balance-falls-and-crossed-feet-are-never-held
title: Crossed feet are never held, a standing body stands upright, and losing balance falls
area: animation
kind: fix
status: queued
date: 2026-12-01
tasks: [rule]
tags: [balance, feet, crossed, turn, stairs, StairGait, lean, slope, ragdoll, fall, stance, proof]
what: "The run-up film v2: turning about at the foot of the stairs one leg passed through the other, the feet ended crossed or one behind the other, and standing beside the stairs the body leaned forward with its feet together. The stair gait held the feet wherever they were when it came on, crossed too."
why: "An unbalanced pose reads as broken at once; two legs leave little margin. Kees wants the body always over its feet, and when it truly is not, a fall you can see."
how: "StairGait: a turn on the spot (the facing turning over 45 degrees a second, the body slow) does not start the gait; it lets go at once (fade 20/s, no hold) of feet that are crossed (the right foot not 5 cm to the body's right) or, turning on the spot for 0.25 s, more than 40 degrees off the body's across line; it never starts from crossed feet. The plain feet (FootLock turn steps, G119) step round instead. Gestures: the slope lean only walking (smooth from 0.2 to 0.8 m/s): standing still a body stands upright over its feet. PlayerBody measures balance every frame on the ground as drawn (PlayerBody::Balance, Lua player.balance()): the feet's gap across the pelvis's facing, and standing still the centre of mass (pelvis, chest and head by weight) against the soles' hull. walk_demo falls (ragdoll.limp) after 0.25 s of crossed feet or the centre of mass 3 cm off the feet, gets up, and does its step again (KHY_OPTION_FALL=0 turns it off)."
purpose: "Every humanoid with the starter body. A foot placer (stairs, turns, steps round) never keeps feet that are crossed; a lean or a sway never takes the centre of mass off the feet standing still. A game can make any body fall on player.balance()."
kees: "your feet should be at least half your body width apart ... legs never cross unless an action asks for it ... make the character lose balance, he just ragdolls"
source: "Kees's review of the run-up film v2, 2026-12-01. Andrew's monotone chain for the hull (A. M. Andrew, 1979). Support polygon and centre of mass: Winter, Biomechanics and Motor Control of Human Movement."
settings:
  - name: walk_demo FALL_AFTER
    default: "0.25"
    range: s
    does: how long the feet may stay crossed (or the body off its feet standing) before it falls
  - name: KHY_OPTION_FALL
    default: "1"
    range: 0 or 1
    does: 0 keeps walk_demo standing whatever its balance
proof: [tools/anim_weight/stairs_proof.py, demos/walk_demo/scripts/walk.lua, engine/src/animation/procedural/StairGait.cpp]
related: [animation/a-fast-spin-steps-round-after-the-hips, animation/balance-rules-feet-hips-held-arms, animation/a-turn-about-on-stairs-plans-the-new-way-at-once]
---

## How it was measured

`KHY_PROOF_START=balanceproof tools/anim_weight/stairs_proof.sh` walks the stone stairs' foot: turn about and back
standing, walk over to the everyday steps, turn about there, jog back and turn to the flight. The report counts per frame:
crossed (the right foot 2 cm left of the left one, 2 frames), lined up (both down within 5 cm of one line, 6 frames),
narrow and off balance (standing still half a second: under 12 cm apart, or the centre of mass 3 cm outside the feet).

The installed build against this one, the same run (cloud, 1100 frames): crossed 154 to 0, narrow 33 to 0, off balance
33 to 5, the motion verifier 223 to 77 frames. Worse: lined up 2 to 9 (the turn back standing, about 0.15 s mid-turn).
With falls on (1500 frames) the installed build fell 3 times (crossed 27, 15 and 6 cm), this one never.

## What did not work

- Starting the gait only above 0.6 m/s: the slow walk-up tests (StairGait.SlowFeetMeetOnEachTread) failed.
- The 40-degree rule without the turn: feet one ahead of the other walking up count as off the line.
- The same rule arriving at a jog: the gait let go of the staggered feet, the plain feet stepped the back one across, and
  the gait took them again crossed, three times. Held, they stand 29 cm apart; the rule now waits for 0.25 s of turning
  on the spot.
- A spring on the toe lift over two treads (for the shin twitches on the run up): no fewer twitches, a toe in the starter
  stairs' riser. Reverted.

R8: [theory] until the PC run.
