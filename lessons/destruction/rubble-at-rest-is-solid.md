---
id: destruction/rubble-at-rest-is-solid
title: "Broken pieces are walk-through only while they fall; at rest they are solid"
area: destruction
kind: fix
status: queued
date: 2026-11-24
tasks: [218, G148]
tags: [destruction, breakables, debris, rubble, collision, character, raycast, pickup, layer]
what: "After a wall broke (destruction demo, Chaos Buddies), the player walked through the pieces: couldn't stand on them, step over them or pick them up, and rays didn't see them."
why: "Rubble you can't touch reads as fake at once; a destruction game is about what is left lying around."
how: "RigidBreakables put every single piece on the debris layer for ever (characters and rays ignore it, so falling rubble never throws the player). Now that layer is only for falling: once a piece has been slower than restSpeed for Options::solidAfter (0.4 s) and its longest side is at least solidMinSize (6 cm), RigidWorld::setDebris(body, false) moves it to the moving layer (Jolt SetObjectLayer). Gravel stays rubble. solidAfter < 0 keeps the old behaviour."
purpose: "Every breakable made with RigidBreakables: breakable.* in Lua, structures, the destruction demo, Chaos Buddies, Kreative Destruction."
kees: "the pieces that are broken are not like you can't step over them or on them or anything"
source: "Kees 2026-11-24 voice note via the coordinator."
settings:
  - name: RigidBreakables::Options solidAfter
    default: "0.4"
    range: s; < 0 off
    does: how long a piece lies still before it turns solid
  - name: RigidBreakables::Options solidMinSize
    default: "0.06"
    range: m
    does: smaller pieces (gravel) stay walk-through
related: [destruction/rubble-goes-quiet, destruction/real-fracture-where-hit]
---

## Lesson

A collision layer chosen for one moment (falling) must not stick for the
object's whole life. Tie the layer to the state: falling rubble ignores
characters, rubble at rest is ground.

## Proof (tests/test_rigid_breakables.cpp RubbleAtRestIsSolidToCharactersAndRays)

A wall broken by a 10 kg ball: 5 pieces made solid at rest. A narrow
character lowered onto the highest piece (top 0.196 m): feet at 0.196 m
(stands on it), a plain ray sees it. Before (solidAfter = -1): feet at
0.000 m (through the piece), the ray misses. 178 breakable, fracture,
physics and destruction tests pass.

## Rubble that settled inside a character (2026-11-28)

Kees found in Kreative Destruction that rubble could launch the player.
Falling rubble passes through characters, so a piece can come to rest
inside one; turning it solid there made the character controller push out
of it at once. solidifyRubble now looks for pieces whose bounds overlap a
character's capsule (RigidWorld::bodiesInBox with the rubble) and leaves
them rubble until the character has stepped out
(RubbleWaitsForTheCharacterInsideItBeforeTurningSolid). [theory] as the
cause: in that test, without the wait, the piece turned solid inside the
capsule and the character moved only 0.29 m/s, so the launch Kees saw is
not reproduced yet; it needs the game's case (what the player did).
