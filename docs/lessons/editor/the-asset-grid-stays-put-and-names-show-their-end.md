---
id: editor/the-asset-grid-stays-put-and-names-show-their-end
title: "The asset grid keeps its order and shows the end of long names"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, assets, grid, usability]
what: "The grid put the models the game uses first, so placing one moved it to the front and the grid shifted under the mouse: a drag or Place took the wrong model. Long names were cut at their start, so 30 road tiles all read SM_Env_Road_l."
why: "Tester usability log 19 Dec rows 15, 21, 28, 41."
how: "EditorBuilderUi: the grid takes the pack rows only (the list view keeps its In this game heading); a tile name too wide loses its pack prefix (SM_Env_), then shows '..' and its end."
purpose: "What is under the mouse stays under the mouse, and look-alike assets can be told apart at a glance."
proof: [engine/src/modules/EditorBuilderUi.cpp]
source: "EDITOR, tester usability log 19 Dec"
---

## How to check it

proof-recipe.md "Click fails batch 3".
