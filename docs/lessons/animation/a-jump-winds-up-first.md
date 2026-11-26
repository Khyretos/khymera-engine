---
id: animation/a-jump-winds-up-first
title: "A jump winds up: a tap skips, a standing hold squats, a running hold braces"
area: animation
kind: direction
status: queued
date: 2026-11-26
tasks: [241]
tags: [jump, locomotion, wind-up, squat, long-jump]
what: "The jump left the ground the frame the button went down; the jump clip's own crouch was skipped (122e) because it would have played in the air."
why: "Kees 2026-11-26: a skip jump on a tap (balance on the back foot, push off, land on both feet with the knees bent), a standing hold jump with a squat, a running long jump with a gymnast's brace; balance first, load the knees, then spring; realistic movement, the fun comes from slaps and ragdolls."
how: "Locomotion::Settings::windup (on in the starter, Chaos Buddies and Kreative Destruction). Locomotion::Input::upHeld says the button is down. A tap waits skipWindup (0.15 s) on the ground, then jumps as before. Held past holdAfter (0.12 s): slower than longJumpMinSpeed (4.5 m/s) it squats, loading over squatTime (0.45 s), and jumps on release up to (1 + squatBoost 0.3) times as fast (about 1.7x as high; by itself after squatHold 1.5 s); faster it is a long jump after braceTime (0.2 s), going up at longJumpUp (0.8) of the speed and on at longJumpForward (1.2) times the run. Walking off an edge mid wind-up still jumps. The body poses the jump clip's own crouch by the load (Locomotion::windup()) and carries on from it at take-off."
purpose: "Every character jump: the push-off happens on the ground, where the legs can show it."
proof: [tests/test_locomotion.cpp, engine/src/Locomotion.cpp, games/template/animation/PlayerBody.cpp]
source: "Kees 2026-11-26 15:11 NL (TASKS 241). Squat depth and time: Bobbert et al., 'Why is countermovement jump height greater than squat jump height?', Med Sci Sports Exerc 1996."
related: [animation/a-standing-step-starts-where-the-foot-is]
---

## What happened

`Locomotion::jump` set the controller's jump speed the frame "go up" was pressed. The body could only
play the clip from its push-off on (122e), so there was no crouch, no load, no brace.

## The fix

The wind-up is a short phase on the ground (`Locomotion::Windup`): skip, standing or long, with its
load 0..1. Tests: `LocomotionJump.*` (a tap waits 0.15 s; a longer squat goes higher, at most about
1.7x; a running hold goes lower and further; off an edge mid wind-up still jumps; off = as before).

## How to check it

Walk the starter game: tap jump (a quick dip, then up), hold jump standing (a squat, let go: higher),
sprint and hold (a brace step, a long low jump). The motion verifier stays green. [theory] until
films on the PC; the skip's rear-foot balance and the gymnast's arm swing need the PC films to tune.

## Lesson

The push-off belongs on the ground: give a jump its wind-up there, and let the animation show the load.
