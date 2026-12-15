---
id: editor/scene-tree-names-never-show-internal-keys
title: "Scene tree rows are named by their file, never an internal key"
area: editor
kind: fix
status: queued
date: 2026-12-15
tasks: [G708]
tags: [scene tree, names, models, generated assets]
what: "Row 158 audit: the Scene tree named models by internal keys: Character Creator \"1117 #1122\", Goblin Horde \"ual#0.95,0.72,0.25 #1\", Biomes \"khy:grass:0.400:0.300:0.500:0.160:7\"."
why: "A row with no name of its own took the text after the last slash of the model's path, and generated assets, tinted variants and meshes made in code have keys there, not file names."
how: "editor::modelRowName: a generated asset 'khy:grass:...' is 'Grass (generated)', a variant 'ual#...' is 'ual (variant)', a number only or nothing is 'Model (made in code)', a file its file name. Test EditorShell.ModelRowsAreNamedByTheirFileNeverAnInternalKey. [theory: not built]"
purpose: "Every row in the tree reads as a thing a person put in the scene."
proof: [engine/src/EditorShell.cpp, engine/src/modules/EditorModule.cpp, tests/test_editor_shell.cpp]
source: "row 158 audit partial on 2267162eb/b10a04365, fault 6"
related: []
---

## How to check it

Open Biomes, Goblin Horde and Character Creator in the editor: the Scene tree shows "Grass (generated) #n",
"ual (variant) #n" and "Model (made in code) #n", with no colons or comma lists.

## Lesson

A key is for code; a label is for people. Make the label from the key in one named function, and test it with real keys.
