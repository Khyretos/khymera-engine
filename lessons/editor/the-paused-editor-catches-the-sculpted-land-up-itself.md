---
id: editor/the-paused-editor-catches-the-sculpted-land-up-itself
title: "The paused editor catches the sculpted land up itself"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G919]
tags: [editor, terrain, pause, sculpting]
what: "Sculpting the land with the game paused changed the heights but the view kept the old land (and the old collision) until the scene was opened again."
why: "Proof run of G919 on a5bb6ba30, 20 Dec: the paused editor never redraws the land while you sculpt."
how: "The application skips every module's update() while paused, and ScriptTerrain::update is what rebuilds dirty chunks, the look and the collision. touched() now gives 300 frames of catch-up; ScriptTerrain::updateAfterEdit runs update with one frame's time and no grass regrowth, called from the editor's scene overlay only while paused, and stops early once nothing is dirty."
purpose: "Whatever the editor changes shows at once, paused or running."
proof: [engine/src/ScriptTerrain.cpp, engine/src/modules/EditorViewport.cpp, tests/test_script_terrain_world.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

Pause the game, sculpt with the Terrain brush: the hill grows under the brush and a dropped box lands on it. Test ScriptTerrain.ThePausedEditorsSculptingIsCaughtUpWithoutTheGameRunning (not run here).

## The lesson

Anything the editor changes while paused must not wait on a module's update(): find who rebuilds it and call that from the editor's own per-frame code (as the script draw lists before, ScriptModule::buildDrawLists).
