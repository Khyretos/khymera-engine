---
id: editor/save-as-stays-put-ground-kind-prefab-delete-search-all
title: "Save As keeps its buttons still; ground kind, prefab delete, search show all"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, scenes, prefabs, search, physics, usability]
what: "Save Scene As grew a path line while typing and pushed Save under the click; a road tile had no walkable kind; an empty-looking prefab could not be removed; search showed 5 of 15 scene hits with no way to the rest."
why: "Tester usability log 19 Dec rows 3, 35, 43, 44."
how: "Save As: fixed width, folder and open scene shown, every line always drawn, name prefilled. Kind > Static ground (walkable) makes a fitted box collider. Prefabs: model only / empty labels, right-click Delete to the bin. Search: Show all N in the Scene tree."
purpose: "What is clicked is what was aimed at, and every thing the editor lists can be reached and removed."
proof: [engine/src/modules/EditorScenesUi.cpp, engine/src/modules/EditorPrefabUi.cpp, engine/src/modules/EditorSearchUi.cpp, engine/src/modules/EditorInteractUi.cpp]
source: "EDITOR, tester usability log 19 Dec"
---

## How to check it

proof-recipe.md "Click fails batch 4".
