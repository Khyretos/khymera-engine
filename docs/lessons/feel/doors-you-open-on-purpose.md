---
id: feel/doors-you-open-on-purpose
title: Doors are held and pushed; locked doors budge and say why
area: feel
kind: technique
status: merged
date: 2026-11-16
tasks: [210]
tags: [doors, interaction, stealth, noise, speech bubble]
what: Opening a door is a deliberate act - the hand reaches the handle, the stick pushes or pulls - and a locked door tells you it is locked by not moving.
why: "Kees: you need to actually feel out the door. A door that swings open on a button press feels like a menu, not a place."
how: kke/Door.h - hold interact (the hand goes to the handle), stick towards the door pushes, away pulls; locked doors budge a degree and the bubble says why after 0.5 s; rusty doors burst open when run into at 3 m/s (a run); every creak, rattle and bash is noise for kke/Hearing.h.
purpose: Doors in any game that feel physical, and that make stealth (noise through open ways) possible.
settings:
  - name: reach
    default: 1.3
    range: 0.8 to 2 m
    does: How near the handle the hand gets there.
  - name: swing
    default: 110
    range: 60 to 200 degrees a second
    does: How fast a door follows a full stick.
  - name: bashSpeed
    default: 3.0
    range: 2.5 to 6 m/s
    does: The run that bursts a rusty door.
  - name: sayAfter
    default: 0.5
    range: 0.2 to 1.5 s
    does: Trying a stuck door this long brings the bubble ("Locked. We need a key.").
  - name: passableAngle
    default: 60
    range: 40 to 90 degrees
    does: From this angle the door's collider goes and you can walk through.
proof: [tests/test_dungeon_rules.cpp, showcase/3d-gameplay/task210/]
---

## What happened

Kees (2026-11-15): doors should need the hand to reach, a hold and a push or pull with the stick; a
locked door should be felt (it doesn't budge) and a bubble should say so; a rusty one can be forced by
running into it, loudly, and the noise should alert enemies only through open ways.

## The fix

`engine/include/kke/Door.h`, `engine/src/Door.cpp` (the logic), Lua `door.*` and `hearing.*`
(`engine/src/ScriptHearing.cpp`), the dungeon demo's `scripts/rule_book.lua` (the leaf turns about its
hinge, the collider goes when passable, the bubble follows the head, noises go to the foes and guard).

## How to check it

`Door.*` tests (push opens, wrong way stays shut, locked budges and says so, the key opens it, a run
bashes a rusty door); `RULES_SHOW=doors` in the dungeon demo plays all of it for the video.

## Lesson

Make the player do what a door needs (reach, hold, push) and let a door that won't move speak through
its feel first and words second; then every door is also a sound, which is what stealth is made of.
