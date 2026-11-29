---
id: physics/a-script-moved-kinematic-body-moves-its-model
title: "A Kinematic body a script moves takes its model with it"
area: physics
kind: fix
status: queued
date: 2026-11-26
tasks: [G105]
tags: [kinematic, prefab, lift, moving platform, lua, editor, model]
what: "Lesson 0g's lift: a script gave a prefab copy's Kinematic body a velocity (physics.setVelocity on prefab.body). The body rose and carried the player, but the drawn cube stayed where it was, so you rode an invisible lift. A Kinematic copy only ever had its model move its body, never the other way round."
why: "What you see must be what you stand on: a beginner's first moving platform looked broken."
purpose: "Lifts, doors and moving platforms made with a few lines of Lua on a Kinematic body."
how: "ScriptPrefabBodies: while the game runs, a Kinematic copy whose model nobody moved since its body was last put, and whose body is now somewhere else (more than 0.1 mm or a tiny turn: not the float noise of a body that reached where the model sent it), has its model put where the body is. The first time, where the editor had it is kept; when the editor is back it goes back there and the body stops. A script that moves the model instead still moves the body (moveKinematic)."
source: "Lessons thread on b63 (in-editor mouse, gap G105, coordinator 2026-11-26 12:59). Check tools/editor/kinematic_lift_check.py."
related: [physics/layers-change-while-it-runs]
---

## Lesson

When two things can each move the other (a model and its body), decide each
frame who moved: the one that changed since the last sync leads. Comparing with
what you last wrote, not with zero, tells "nobody touched it" from "it is at
the origin".

## Proof [proven, cloud headless; PC and editor return theory]

tools/editor/kinematic_lift_check.py (khy_demo, headless, a cube with a
Kinematic body pushed up at 1 m/s for 24 frames): before the fix the model
stayed at 1.000 m while the body rose to 1.400 m; after it both are at 1.400 m.
The editor putting it back on return is not tested yet.
