---
id: editor/a-click-on-the-ground-picks-the-terrain-row
title: "A click on the ground picks the Terrain row, and its eye hides the land"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G917]
tags: [editor, terrain, picking, visibility, usability]
what: "On the KD level a click on the road or ground picked nothing or a loose \"Mesh 10 (Scripts, own material)\": a land chunk the editor listed as its own mesh. Delete and the eye on it did nothing, and the eye on the Terrain row only flipped its icon."
why: "LIST tier-1 row G917; real-click check on the KD level 19 Dec."
how: "ScriptTerrain names its chunk meshes (Terrain chunk N (made by look.lua)), hides them with setHidden, and drawsWith(mesh) lets the scene list leave them out. pickAt casts a physics ray at the land's own body when nothing else is hit and picks the Terrain row. The row's eye calls setHidden with an undo step."
purpose: "Every surface in the view answers a click with a row whose Delete and eye work, or that says which script made it."
proof: [engine/src/ScriptTerrain.cpp, engine/src/modules/EditorViewport.cpp, engine/src/modules/EditorWatchUi.cpp, engine/src/modules/EditorModule.cpp, tests/test_script_terrain_world.cpp]
source: "EDITOR, LIST tier-1 rows 19 Dec"
---

## How to check it

proof-recipe.md "Ground picks the Terrain row (G917)". Test ScriptTerrain.AHiddenLandStillHoldsThingsUpAndThePickRayMeetsIt.
