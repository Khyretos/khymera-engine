---
id: editor/a-moved-box-is-not-taken-out-with-its-original
title: "A box moved into the scene is not taken out with its script original"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G984]
tags: [editor, scene, physics, move-into-scene, bodies]
what: "After File > Move Script Content into Scene the physics body count climbed about 120 a second and never stopped (1015 to 45,024 in 6 min), also after a save and restart. Ctrl+Z stopped it but left the extra bodies."
why: "Phone thread, G899 step 4 on 20392d736 (20 Dec): only the 61 moved scene_box pieces made it climb."
how: "The saved body edits (removedBodies and the rest) find static bodies by where they stand and their size. A moved box's prefab copy stands where its script original stood, so it had the original's key. Every half second takeOutRemovedBodies took the copy's body out of the world, and updatePrefabBodies, finding no body, made a new one. Now ScriptModule::scriptStaticBodies leaves out every prefab copy's body, so the edits touch only the scripts' static bodies. Test EditorScenes.ABoxMovedIntoTheSceneIsNotTakenOutWithItsScriptOriginal replays ten rounds: 12 bodies the old way, 3 now."
purpose: "What the editor deletes by place is the script's, never the scene copy that took its place."
proof: [engine/src/modules/ScriptModule.cpp, tests/test_ids.cpp]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

KD scratch copy on the shadow desktop: File > Move Script Content into Scene, then watch the Rigid bodies panel (or the log's body count) for 5 min: it holds near the start count. Save, restart and watch 5 min more: still steady. Not run here.

## The lesson

A key made from where a thing stands is shared by whatever stands there next: when a copy takes an original's place, say which of the two an edit is for.
