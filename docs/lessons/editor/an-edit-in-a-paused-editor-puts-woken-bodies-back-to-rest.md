---
id: editor/an-edit-in-a-paused-editor-puts-woken-bodies-back-to-rest
title: "Move into Scene in a paused editor puts the bodies it woke back to rest"
area: editor
kind: fix
status: queued
date: 2026-12-21
tasks: [G984]
tags: [editor, physics, sleep, undo, scene]
what: "After Move into Scene, its Ctrl+Z or its redo, 500+ bodies stayed awake in KD (7 before) until the editor was restarted. Taking a body out of the physics or putting one in wakes what rests round it, and a paused editor never steps, so nothing could fall asleep again. Also: a body taken out for an edit does not exist() but is kept, and two removers skipped it."
why: "G984 round 2 (phone line 78 on 23ff9c932): the count was fixed, the awake bodies and 24 extra bodies after Ctrl+Z were left."
how: "moveIntoScene and its undo and redo remember what was awake before and, paused only, sleep every body awake after it that was not (the copy stands where its original stood). dropPrefabBody and dropAssetBodies remove a taken-out body too. Undo logs 'N bodies, M before the move' when the count differs. Lua physics.world() returns the whole world's bodies and awake count."
purpose: "An edit in a paused editor leaves the physics as calm as it found it, and a proof run can read the counts instead of the screen."
proof: [engine/src/modules/EditorScenesUi.cpp, engine/src/modules/ScriptPrefabBodies.cpp, engine/src/modules/ScriptInteractions.cpp, engine/src/modules/ScriptModule.cpp, tests/test_ids.cpp]
source: "EDITOR, G984 round 2, 21 Dec"
---

## How to check it

`khy_tests --gtest_filter=EditorScenes.*` passes. In the editor, pause, Move a script's content into the scene, then Ctrl+Z and Ctrl+Y: the log says "N bodies it woke are at rest again" each time and the Inspector's Physics now Awake goes back to what it was. A scratch level with crates on slabs and breakables (cloud run) went 16 awake to 0 after each step; KD needs the PC check.

## The lesson

An edit made while paused has to put the world back to rest itself: nothing else will step it there.
