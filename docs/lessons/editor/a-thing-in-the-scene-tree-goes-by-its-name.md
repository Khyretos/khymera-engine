---
id: editor/a-thing-in-the-scene-tree-goes-by-its-name
title: "A thing in the scene tree goes by its name, its file in the tip"
area: editor
kind: fix
status: queued
date: 2026-12-07
tasks: [G351]
tags: [editor, scene-tree, names, polish]
what: "The panel audit (EP-4): the player showed in the Scene tree as UAL1_Standard.fbx, its model file, because only a name given in the tree or by models.name was used."
why: "Many things share one model file (every character body is the same mannequin), so a file name tells them apart from nothing."
how: "A row's name is its own name, else its prefab's (ScriptModule::prefabNames), else the name a game watches its body under (watch::players, the template's Player), else the file. The file is in the row's tooltip."
purpose: "The tree reads as the scene's things: Player, not a file."
---
Code: engine/src/modules/EditorModule.cpp (appendModelRows), EditorShellUi.cpp (the row's tip).
