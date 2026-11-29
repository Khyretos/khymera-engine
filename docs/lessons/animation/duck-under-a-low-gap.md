---
id: animation/duck-under-a-low-gap
title: "A gap lower than the body: duck, then crouch, then crawl, read from four rays"
area: animation
kind: fix
status: queued
date: 2026-11-26
tasks: [G120]
tags: [crouch, crawl, duck, low-roof, capsule, rays, c4-hole]
what: "Kees (Chaos Buddies C4 hole): the character could not get through a hole lower than itself. The only step down from standing was the crouch, at 1.85 m of room, with a 1.2 m capsule that needed 1.3 m; a hole between 1.3 and 1.85 m had no posture of its own, and the room was read only straight up over the feet and two points ahead."
why: "Only a gap too small for every posture may stop the body; anything bigger is a bug the player sees as a wall that is not there."
how: "khy/LowGap.h: forward rays from the head, torso, hips and knees (shares 0.93, 0.65, 0.5, 0.28 of the height, 0.85 m ahead) plus up rays over the feet, ahead and under the front edge each forward ray met give the room. Under 1.85 m: a duck, the capsule cut to the room (down to 1.25 m) and duckHead bends the spine (75 %) and neck (25 %) forward, the head turned back up, until the head is under the roof (the game passes the roof's height in model space); hips and legs keep the IK's pose. Under 1.3 m: the crouch walk, ducking further, capsule down to 0.9 m. Under 0.95 m: hands and knees. All three players. [theory] until a PC film."
purpose: "Any character and any opening: measure where the body is going, pick the tallest posture that fits, and fit the drawn pose under the roof with a small procedural bend instead of a clip per height."
proof: [tests/test_low_gap.cpp, engine/src/animation/procedural/LowGap.cpp]
source: "TASKS G120 (Kees 2026-11-26 19:54 and 19:57 NL)"
related: [animation/crawl-through-low-spaces, animation/a-body-over-you-is-not-a-ceiling]
---

## How to check it

`KHY_POSTURE_LOG=1` logs each change with the room, the capsule and which rays hit. Walk into a hole 1.6 m high:
the body ducks, its head clear of the lintel, and walks through; 1.1 m: it crouches lower than the crouch walk;
0.85 m: hands and knees. A plain wall stays a wall: no duck in front of it.

## Lesson

Ask what fits before you ask what to play: the room over the way in decides the posture, the posture decides the
capsule, and a small bend fits the drawn body to the exact room. A ladder of fixed postures always leaves a band
of openings that nothing passes. Lower than hands and knees (a belly crawl on the arms) is the next step.
