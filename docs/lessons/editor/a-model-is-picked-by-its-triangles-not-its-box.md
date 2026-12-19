---
id: editor/a-model-is-picked-by-its-triangles-not-its-box
title: "A model is picked by its triangles, not its box"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, picking, models, skinning]
what: "Tester on 5f6dd2289: a right-click on the grass behind the player gave Player #1. pickAt picked models by their boxes (both buttons), and a character's box reaches past its arms and legs."
why: "Kees's rule: everything selectable, what you click is what you get (coordinator 19 Dec 18:19Z)."
how: "ModelModule::rayHit takes the ray into the model's space and tests its triangles (Picking rayTriangle), a skinned part posed by boneWorld x inverseBind. pickAt tests models nearest box first; the hover outline stops at the first hit, a click or Tab tests all for the Tab list. No triangles: the box."
purpose: "A click picks the thing drawn under the mouse, not one whose box happens to cover it."
proof: [engine/src/modules/ModelModule.cpp, engine/src/modules/EditorViewport.cpp, tests/test_picking.cpp]
source: "EDITOR, BUILD click recheck 19 Dec"
---

## How to check it

Test Picking.RayTriangleMeetsItsFaceAndMissesPastItsEdge. proof-recipe.md "Pick by triangles": click the grass beside a
standing character's legs and between its arm and body: the ground (or nothing), not the character.
