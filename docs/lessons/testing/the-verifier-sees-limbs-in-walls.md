---
id: testing/the-verifier-sees-limbs-in-walls
title: "The motion verifier fails a limb or a held item inside a wall"
area: testing
kind: method
status: queued
date: 2026-11-26
tasks: [rule]
tags: [verifier, walls, held-item, clipping]
what: "The verifier checked limbs against the body and the ground under the feet, not against walls: an arm through a wall or a sword in a pillar passed."
why: "Kees R11 (2026-11-26): nothing passes through walls, everything reacts."
how: "MotionVerifier::Frame::solid (a segment query): each arm and leg bone and each held capsule's line, cut throughTrim (3 cm) short at both ends, is asked both ways; the share between the two hits is inside. More than Limits::through (2 cm) is a 'through' violation. The starter, Chaos Buddies and Kreative Destruction bodies feed it the level's static bodies (what is carried or knocked about is left out)."
purpose: "Every motion run: clipping into the level is caught by the run, not by Kees."
proof: [tests/test_motion_verifier.cpp]
source: "Walk thread hand-off 2026-11-26 (R11 verifier check)"
related: [animation/a-held-weapon-is-drawn-from-the-pose-that-is-drawn]
---

## How to check it

`MotionVerifier.ALimbThroughAWallFailsAndOneOnItDoesNot`: a forearm through a 6 cm wall fails, a hand
against it does not. In a game: `player.verifyMotion(true)` and walk into a wall with a sword out.

## Lesson

A check that does not know the world's walls cannot catch what goes through them.
