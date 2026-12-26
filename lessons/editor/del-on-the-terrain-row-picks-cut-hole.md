---
id: editor/del-on-the-terrain-row-picks-cut-hole
title: "Del on the Terrain row picks Cut hole, and hidden land takes its grass along"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G917]
tags: [editor, terrain, delete, visibility]
what: "Del on the Terrain row opened the Terrain panel but left Raise picked and hid the land, as the eye does. With the land hidden its grass blades stayed drawn, floating where the ground was."
why: "Shadow-desktop proof of G917 on f6489df32, 20 Dec (step 4 FAIL)."
how: "deleteOne looked for the land among RigidWorld::bodiesInBox, which lists boxes, not the land's height field; it missed it and fell through to the 'a module's thing goes for this run' branch, which hides. The land is now asked about first (terrainOwnerOf), before any body search, and Del picks Cut hole (m_brush.mode) as it opens the panel. ScriptTerrain::render draws no grass blades while hidden."
purpose: "Del on any row does what its words say; hiding the land hides all of it."
proof: [engine/src/modules/EditorBuilderUi.cpp, engine/src/ScriptTerrain.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

proof-recipe.md "G917 r2 Del on the Terrain row". Not run here.

## The lesson

A special case that hangs on finding a thing in a list must be sure the thing is in that list: ask about the special thing by its own id first.
