---
id: editor/dont-save-writes-nothing-and-a-faulty-file-is-never-overwritten
title: "Don't Save writes nothing, and a file with a fault is never saved over"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G924, G914]
tags: [editor, scenes, saving, physics]
what: "Shadow desktop on 5f6dd2289: after Don't Save on a scene tab switch, editor_placed.json already held the unsaved script tile change; \"collider\": \"blob\" in interactions.json made every model \"not solid\" with no word, and Save colliders would have written over the file; Cancel was cut off in Open another project."
why: "Coordinator relay of the shadow-desktop click results, 19 Dec (Scenes 3, Physics 8, row 33)."
how: "Opening a scene writes only the scene name (ScriptModule::rememberOpenScene), Don't Save undoes back to the save (UndoStack::revertToSaved); a fault in interactions.json is logged as an error once and shown in Physics, and Table::save refuses to overwrite it; ask buttons wrap; Projects hides a filtered-out pick and asks while an editor it started is still starting."
purpose: "Don't Save means nothing reaches the disk, a typo in a data file never costs the file, and every ask's buttons can be clicked."
proof: [engine/src/modules/EditorScenesUi.cpp, engine/src/Interactions.cpp, engine/src/modules/EditorProjectsUi.cpp, tests/test_editor_edits.cpp, tests/test_interactions.cpp]
source: "EDITOR, shadow desktop 19 Dec"
---

## How to check it

proof-recipe.md "Shadow-desktop fails 19 Dec" (item 10 on 5f6dd2289).
