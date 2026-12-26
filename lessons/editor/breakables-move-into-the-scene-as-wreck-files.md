---
id: editor/breakables-move-into-the-scene-as-wreck-files
title: "Breakables move into the scene as wreck files the scene puts back"
area: editor
kind: direction
status: queued
date: 2026-12-19
tasks: [G906]
tags: [editor, scenes, breakables, level-content]
what: "Move into Scene took models, boxes and lights but left breakable houses with their script, so a level's houses stayed script content the editor could not own."
why: "LIST row G906 (TOP); user rule 19 Dec 16:21 NL: only terrain comes from scripts, everything else is editor scene content."
how: "A breakable row is saved as it lies with saveWreckFile into scenes/parts/<key>.json; ScriptModule::addSceneWreck loads it (source scene) and keeps it in editor_placed.json sceneWrecks, put back at every start; the original goes by its key in removedBodies. Undo removes the copy and brings the original back."
purpose: "Every breakable in a level can become the level's own content, edited and saved with the scene."
proof: [engine/src/modules/EditorScenesUi.cpp, engine/src/modules/ScriptModule.cpp, engine/src/EditorEdits.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, LIST rows 19 Dec"
---

## How to check it

proof-recipe.md "Breakables into the scene (G906)". Test EditorEdits.BreakablesMovedIntoTheSceneReadBack.
