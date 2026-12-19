---
id: editor/the-terrain-panels-undo-takes-back-only-the-land
title: "The Terrain panel's Undo takes back only the land's own steps"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G925]
tags: [editor, terrain, undo, usability]
what: "The Terrain panel's Undo was Ctrl+Z: with a model moved after a brush stroke, it took back the move, not the stroke."
why: "LIST row G925; tester usability log 19 Dec row 8 (the Undo History list itself came with click fails batch 1)."
how: "The panel's Undo and Redo are enabled only when the next step's label starts with Terrain; greyed, their tip names the step that is next and points to Edit > Undo."
purpose: "A button in a panel changes only what that panel is about."
proof: [engine/src/modules/EditorTerrainUi.cpp]
source: "EDITOR, LIST rows 19 Dec"
---

## How to check it

proof-recipe.md "Terrain panel Undo (G925)".
