---
id: editor/a-breakables-row-moves-into-the-scene-too
title: "A breakable's row moves into the scene too, and its script is listed"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G906]
tags: [editor, scenes, breakables, move-into-scene]
what: "Move into Scene could take breakables (G906: into scenes/parts/), but nothing led there: a breakable's tree row had no Move into Scene, and File > Move Script Content into Scene did not list shed_furniture.lua or meteor_house.lua, which made only breakables."
why: "Shadow-desktop proof of G906 on f6489df32, 20 Dec."
how: "The tree menu offered it only for model, body and baked-light rows; a breakable row (Kind::Soft with a breakable behind it) is offered it now. The File menu's list came from ScriptModule::scriptsWithContent (models, static boxes, lights); EditorModule::breakableScripts adds the files that made breakables still their own, counted with the rest."
purpose: "Everything a script placed in a level can become the scene's own from the editor (Kees 19 Dec: only terrain comes from scripts)."
proof: [engine/src/modules/EditorShellUi.cpp, engine/src/modules/EditorScenesUi.cpp, engine/src/modules/EditorWatchUi.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

proof-recipe.md "G906 r2 breakables into the scene". Not run here.

## The lesson

A new kind a function takes must also be offered wherever that function is reached from: the menus and lists that lead to it.
