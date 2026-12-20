---
id: editor/a-paused-editor-keeps-bodies-with-their-models
title: "Paused, a copy's body is made at once and follows its model when it is moved"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G924]
tags: [editor, physics, prefabs, pause, overlap-finder]
what: "Two crates with a Rigid body were placed into each other while paused, and Find overlapping things saw no pair: Rigid bodies said 1015, but 1012 were checked. After a run, one crate was moved apart, and its collider stayed on the other crate, so the pair stayed listed."
why: "Phone-thread G924 r2 step 2 on dbd4c24c8, 20 Dec."
how: "Prefab copies get and move their bodies in updatePrefabBodies, and interactions colliders in syncAssetBodies, both from update(). The Application skips update() while paused, which is how the editor opens. ScriptModule::frameStart now calls holdPrefabBodiesPaused() when paused. It makes a missing body where the model stands (held kinematic for an editor copy) and puts a moved copy's body where its model is now, standing still. It also calls syncAssetBodies(paused), which sets a moved copy's colliders in place instead of driving them, since no physics step comes to carry them. Nothing of the game runs."
purpose: "What the editor shows and what the physics and the overlap finder see are the same scene, paused or not."
proof: [engine/src/modules/ScriptPrefabBodies.cpp, engine/src/modules/ScriptInteractions.cpp, engine/src/modules/ScriptModule.cpp, engine/include/khy/modules/ScriptModule.h]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

Paused: place a crate from Assets, give it a Rigid body, Ctrl+D. Find overlapping things lists the two crates, and the bodies checked count goes up by 2. Move one copy apart with the gizmo or the Inspector: the Colliders view shows its box on it, and the finder lists no pair. Run for a few seconds, pause, move one apart: the same. Run again: it goes on from where it was put. Not run here.

## The lesson

Anything the editor changes while paused must reach every system that answers questions about the scene, not only the drawing: a pause stops update(), and it doesn't stop the questions.
