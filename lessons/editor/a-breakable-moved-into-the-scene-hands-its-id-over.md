---
id: editor/a-breakable-moved-into-the-scene-hands-its-id-over
title: "A breakable moved into the scene hands its id over to the game's scripts"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G906]
tags: [editor, scene, breakables, scripting]
what: "After Move into Scene, a house became a new breakable from scenes/parts with new ids, so a game that follows its houses by id (KD's jobs and medals) lost the moved house."
why: "KD thread asked for a handover after G906; the original is only deleted by key, so its id is still known."
how: "editor_placed.json sceneWrecks maps file -> original key. ScriptModule::addSceneWreck runs hook BreakableHandover({old id}, new ids, key) each time the copy is put back (also at start); removeSceneWreck (Ctrl+Z) runs it the other way."
purpose: "Moving a game's breakable into the scene never breaks the game logic that follows it."
proof: [engine/src/modules/ScriptModule.cpp, engine/src/EditorEdits.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, KD handover ask 19 Dec"
---

## How to check it

proof-recipe.md "Breakable handover hook (G906)".
