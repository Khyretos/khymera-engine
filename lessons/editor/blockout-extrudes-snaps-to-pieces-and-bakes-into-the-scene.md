---
id: editor/blockout-extrudes-snaps-to-pieces-and-bakes-into-the-scene
title: "Blockout shapes extrude, snap onto placed pieces and bake into the scene"
area: editor
kind: direction
status: queued
date: 2026-12-19
tasks: [G934]
tags: [editor, level, blockout, csg, engine-first, parity]
what: "The Level panel had brushes, cuts, grid snap and a mesh bake, but no face extrude, no snap onto Synty pieces, and the baked mesh only reached a game through a script."
why: "LIST row G934 (parity ledger: modelling mode Partial); Kees 19 Dec: level content is editor scene content, not scripts."
how: "Level.h extrudeBrushFace, resizeBrushFaceTo, snapToEdges, snapBrushToBoxes, brushBounds; Level panel: Shift on a side's square extrudes, Snap to pieces (scene model bounds + prop entities), Bake into scene places levels/<name>.obj with an Exact collider."
purpose: "A blockout room with a cut doorway is built, baked and walked through in Play without a line of script."
proof: [engine/include/khy/Level.h, engine/src/Level.cpp, engine/src/modules/EditorLevelUi.cpp, tests/test_level.cpp]
source: "EDITOR, LIST rows 19 Dec"
---

## How to check it

proof-recipe.md "Blockout: extrude, snap to pieces, bake into scene (G934)".
