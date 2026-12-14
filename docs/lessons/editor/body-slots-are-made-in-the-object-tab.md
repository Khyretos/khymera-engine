---
id: editor/body-slots-are-made-in-the-object-tab
title: "Body slots (a hip, the back) are made in the Object tab, on a bone"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G135]
tags: [editor, slots, character, bones, interactions, gizmo]
what: "Windows proof on a8252948f: the editor had no way to add a hip or back slot. The Object tab's Slots section only added interaction points (+ point, seat, hands, feet, elbows, knees); slots of kind slot came only from Lua slots.add, although its doc said the editor placed them."
why: "The slot data (kind slot, a bone, a place in its space, fits) and slots.* landed first; the editor part was never built, and the shape rows, overlay and gizmo all worked in the thing's own space, not a bone's."
how: "On a model with a skeleton the Slots section has a Body row: + hip_l, + hip_r, + back (pelvis, spine_03) and + slot (any bone), placed beside the bone from the rig's own hip width and facing. A slot's row picks its bone and edits At, Turn (bone space) and Fits. The overlay and gizmo hang slots on their bone (shapeParent). [theory: not built]"
purpose: "Places on a body are set where the body is shown, with the same data Lua reads (Unreal's socket editor in the skeleton view)."
proof: [engine/src/modules/EditorObjectUi.cpp, engine/src/modules/EditorInteractUi.cpp]
source: "Windows proof G135 a8252948f; Unreal skeletal mesh sockets, added in the skeleton editor"
related: [animation/slots-are-data-on-the-character]
---

## How to check it

Pick a character (the starter player), open its Object tab, Slots: press + hip_l and + back. Two slot rows appear with a
bone each; their boxes show on the hip and the back in the scene and follow the body as it animates. Save interactions,
then `slots.list(player.body())` lists hip_l and back, and `slots.attach(player.body(), "hip_l", item)` hangs the item there.

## Lesson

When data gets a Lua side and an editor side, a proof of the Lua side is not a proof of the editor's: check both
before the row says the editor makes it.
