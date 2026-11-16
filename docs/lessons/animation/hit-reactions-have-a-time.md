---
id: animation/hit-reactions-have-a-time
title: "A hit reaction has a time: the body gives and is back"
area: animation
kind: fix
status: queued
date: 2026-11-16
tasks: [196b]
tags: [combat, active-ragdoll, hit-reaction, balance, recovery, facing]
what: "In the 196 PC run only 3 of 15 swings landed: after one light hit on the chest the sparring partner leaned back about 40 degrees, stiff, feet planted, for seconds, and the next swings passed over it. No fall was ever logged."
why: "A hit body that hangs leaned back is neither a reaction nor a fall: it reads as broken, and the fight stops working because the hurt boxes lean out of reach. Weight is intention, not slowness: a body gives at once and comes back at once."
how: "kke::PoweredRagdoll's Reacting state had no time limit and only the pelvis was held, so the torso sagged back under gravity to between calmTilt (18) and fallTilt (50) and stayed. Now a flinch or block lasts at most reactSeconds 0.5, a stagger staggerSeconds 1.1 (steps included); after the first fifth of it the chest is pulled back toward the clip too (recover, ramping in); a hit on the body steps back once with the stance leg planted; the body turns back toward its attacker at turnRate 240 deg/s. When the time is up the clip has it again unless it leans past fallTilt, which falls. Every fall records fallCause (ragdoll.info) and the spar logs it."
purpose: "Any game with powered ragdoll hit reactions: give every reaction a time budget and pull the chest back, so a hit body is never stuck between standing and falling."
settings:
  - name: reactSeconds
    default: 0.5
    range: 0.1 to 5
    does: "How long a flinch or a braced block may keep the body physical before the clip has it again."
  - name: staggerSeconds
    default: 1.1
    range: 0.2 to 5
    does: "The same for a stagger, its steps included."
  - name: turnRate
    default: 240
    range: 30 to 1440
    does: "Degrees a second a hit body turns back toward whoever hit it."
proof: [tests/test_jolt_ragdoll.cpp, tests/test_powered_ragdoll.cpp]
source: "Task 196 PC run 2026-11-16 (showcase/3d-gameplay/task196/spar-auto.mp4), task 196b brief"
related: [animation/hits-land-on-the-part-and-the-balance-decides, animation/limp-bodies-keep-muscle-tone, animation/weight-means-intention-not-slowness]
---

## What happened

The 196 PC run (`spar-auto.log`): one light hit on the partner's body, a `flinch`, and then nothing
landed for many seconds. The partner hung leaned back about 40 degrees, feet planted, until it
dropped without a word in the log and got up again (`the partner gets up` with no `: fall` before).
The cloud run had hit only the arm (the plain stick), so it never showed.

On Jolt (tests/test_jolt_ragdoll.cpp, the humanoid test rig, the 196 settings): a 1.2 m/s chest
flinch leaned the torso to 21 degrees and held the body physical for 1.85 s; a 3 m/s stagger leaned
on to 50 degrees and fell (cause: leaned too far, logged nowhere).

## The fix

`engine/src/PoweredRagdoll.cpp`: a time budget per reaction (`reactSeconds`, `staggerSeconds`); the
chest joins the pelvis in the assist after the first give (`recover`, smoothstep from 20% to 80%
of the budget); a body hit plans one step back along the push (`stepBack` 0.12 m + `stepPerPush`
0.05 x the push, the other foot planted); the facing eases toward the attacker (`turnRate`); a fall
from any path goes through `fall(cause)` and counts. `ScriptRagdoll`: `ragdoll.info().fallCause`,
`.tilt`; the editor's Ragdolls view gets Knock down / Light hit / Heavy hit. The spar logs
`the partner: fall (<why>)` for a fall no hit announced, and `SPAR_TRACE=1` prints the state, tilt
and balance four times a second.

Same Jolt runs after: the flinch leans 6 degrees and is back with the clip at 0.45 s; the stagger
gives 27 degrees, steps twice and is back standing at 1.0 s, 12 degrees at 0.5 s.

## How to check it

`kke_tests --gtest_filter='JoltRagdoll.AChest*:JoltRagdoll.ABigBlow*:PoweredRagdoll.*'`: the
flinch and stagger tests fail on the 196 code (1.85 s held; a silent fall) and pass now. In the game:
`KKE_OPTION_SPAR=auto KKE_OPTION_SPAR_TRACE=1 ./kke demo dungeon`, every `reacting` trace line is
followed by `settling` within about half a second (a stagger about a second).

## Lesson

A powered ragdoll's reaction needs a deadline and a pull on the chest, not just on the pelvis:
without them the body finds a lean the motors hold and stays there, neither standing nor falling.
