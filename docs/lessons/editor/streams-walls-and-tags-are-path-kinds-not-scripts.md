---
id: editor/streams-walls-and-tags-are-path-kinds-not-scripts
title: "Streams, retaining walls and AI tags are kinds of editor path, not script content"
area: editor
kind: technique
status: queued
date: 2026-12-20
tasks: [G781]
tags: [editor, paths, water, walls, tags, scene-content]
what: "A path of kind stream is the engine's flowing water along it (ScriptWater::addRiver, owner 'scene paths'), made again whenever its path changes and when a scene opens; Dig the bed digs the terrain under it. Kind wall bakes a retaining wall mesh with an exact collider. Tags on a path are read by scripts with spline.paths(tag)."
why: "Only terrain comes from scripts (Kees 19 Dec): water, walls and the roads AI drives are level content, so they must be drawn, kept and edited in the editor, while a game's Lua only reads them."
how: "water.river's body was split into finishRiver so C++ can add a river; ScriptModule::setPathWater releases the old streams and adds one per stream path, loadPathWater reads the scene's paths file on open, close and start; the editor's pathsTick compares the streams' JSON a few times a second (not mid-drag) and refreshes the water."
purpose: "Draw a brook down a valley and a wall along a hillside road in the editor, and give AI its roads by tag, with no script and no rebuild."
proof: [engine/src/Spline.cpp, engine/src/ScriptWater.cpp, engine/src/modules/ScriptEditorScenes.cpp, engine/src/modules/EditorPathsUi.cpp, tests/test_spline.cpp]
source: "EDITOR, LIST G781 step 4, 20 Dec"
---

## How to check it

proof-recipe.md "G781 step 4 streams, walls, tags". Tests Spline.AStreamIsFlowingWaterAtItsPointsHeights,
Spline.ARetainingWallStandsFromUnderTheGroundToItsHeight, Spline.TagsAreReadAsWordsAndKeptInThePathsFile,
Spline.ScriptsSampleCurvesAndReadTheEditorsPaths.

## Keep in mind

Streams share the 16-lake limit with scripts' water. A preset's defaults (a wall's height, a stream's depth) are only
written when they differ, so a changed preset default changes old files that kept it.
