---
id: animation/stairs-body-rises-after-the-foot
title: "Stairs: the body rises after the foot lands, not with the capsule"
area: animation
kind: fix
status: queued
date: 2026-11-16
tasks: [122i]
tags: [stairs, capsule, body height, weight, physics]
what: "Going up stairs the character's body went up before its foot reached the step: it looked as if it hit air and was lifted by nothing."
why: "The physics capsule (Jolt CharacterVirtual, WalkStairs with a 0.35 m step up) climbs each riser as soon as it touches it, half a stride before the foot lands; the drawn body followed it at 14/s, so the hips rose first. A person rises because the leg on the higher tread pushes the body up after the foot is down."
how: "PlayerBody draws the body at the floor of the foot that landed last (CharacterIk::leadFloor: the stair gait's lead foot, or the last foot that locked), never above the capsule, followed on a critically damped spring (half-life 0.09 s). The capsule still moves the character: only the drawing waits for the foot. Off the stairs the old 14/s follow is kept."
purpose: "Any character whose physics shape steps up kerbs or stairs ahead of its legs."
kees: "the bounding boxes of the stairs are not very well aligned, it hits the air ... needs to push a little bit through"
source: "Kees 2026-11-15 21:57, on walk_demo after 122h"
settings:
  - name: "KKE_STAIR_BODY"
    default: "1"
    range: "0 or 1"
    does: "0 = the drawn body follows the capsule as before"
proof: [tools/anim_weight/stair_trace.py, showcase/3d-gameplay/task122i/]
related: [animation/stairs-tread-by-tread-gait]
---

## Lesson

Draw the body at the height of the foot that carries it, not at the
physics capsule's: the capsule steps up early, the body rises after the
foot lands.

## Proof (cloud harness, walk_demo stairs station)

Half a riser up after each landing on a higher tread: the capsule is
there 13 frames before the foot (median), the drawn body 7 frames after it.
