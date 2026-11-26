---
id: animation/a-held-weapon-is-drawn-from-the-pose-that-is-drawn
title: "A held weapon is placed from the pose that is drawn, never a frame behind the hand"
area: animation
kind: fix
status: queued
date: 2026-11-26
tasks: [rule, 202b]
tags: [combat, sword, held-item, attach, lag, socket]
what: "In the dungeon spar the partner's blade trailed its fist in fast swings: combat.step (Lua's update) put the sword at the hand bone before the clip moved the hand on, so the sword was drawn where the hand had been a frame before (the walk thread's probe: p99 21 cm at 60 fps, worse at 30)."
why: "Kees (b64 dungeon film, R11): a hand on a weapon never leaves it; a sword that slides off the hand reads as dropped."
how: "ModelModule::attach(item, body, bone, inBone): the item is held in a bone and placed again in computeEveryFrame, after every pose (clips, pose modifiers, ragdolls) and before culling and drawing. ScriptCombat::follow still works out the grip (wrist limit, out of bodies, off the floor) and hands the result over as the item in the hand's bone; a weapon that lies on the floor (the fighter is down) is detached. combat.info(id).gripGap measures the handle against the fist as drawn."
purpose: "Anything that rides a bone (a weapon, a torch, a hat, a shield): attach it, never place it by hand from the bones in a script's update."
proof: [engine/src/modules/ModelModule.cpp, engine/src/ScriptCombat.cpp, demos/dungeon_demo/scripts/sparring.lua]
source: "Walk thread hand-off 2026-11-26 (blade lag p99 21 cm); Kees's b64 dungeon film notes 2026-11-26 13:01"
related: [animation/hold-a-weapon-by-its-hilt-found-from-the-guard]
---

## What happened

`combat.step` runs in the game's script update. It read `models.boneWorld` (the pose drawn last
frame) and set the sword there; the animation then moved the hand on before drawing. So the sword
was always one frame behind the fist: invisible when standing, 20 cm and more in a fast cut.

## The fix

`ModelModule::attach` keeps the item in the hand bone and places it after all posing, just before
drawing. `ScriptCombat::follow` attaches with the grip it worked out; down on the floor it detaches.

## How to check it

`KKE_OPTION_SPAR=auto ./kke demo dungeon`: the run fails with "R11: ... sword is drawn N cm from its
fist" if a sword is ever more than 3 cm off its fist for 4 frames. Watch a heavy swing slowed down:
the hilt stays in the fist.

## Lesson

A thing held in a hand is placed after the hand has moved, by the module that draws both.
