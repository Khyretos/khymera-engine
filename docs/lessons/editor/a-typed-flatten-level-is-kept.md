---
id: editor/a-typed-flatten-level-is-kept
title: "The Flatten level takes a typed value and keeps it for every stroke"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G961]
tags: [editor, terrain, flatten, input]
what: "The Terrain panel's Flatten level would not take a typed value, only a drag. Each stroke then set it again to the height under its first spot, so a level such as 0.50 could not be used."
why: "Phone thread, G900 on 45d549a92 (20 Dec): the visible Flatten owed for G900 needs a set level."
how: "The level is a text box with - and + steps (inputDouble, 2 decimals), not a drag field. Typing a value sets TerrainBrush::flattenKeepsLevel, and then the strokes, the KHY_EDITOR_TERRAIN_STEP flatten steps and terrainBegin keep that level. Before, each of them wrote the first spot's height over it, and a path's Level the ground set it to 0. A 'From the first spot' box turns the old way back on."
purpose: "A number the user types is the number used, until they say otherwise."
proof: [engine/src/modules/EditorTerrainUi.cpp, engine/include/khy/TerrainBrush.h]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

KD scratch copy, The town, F2, Terrain panel, Flatten: click the Level box, type 0.50 and press Enter. "From the first spot" turns off. Stroke over a lawn: the land there goes to 0.50 m (higher than the lawn round it, so it can be seen), and the Level box still says 0.50. Tick "From the first spot" again: the next stroke takes the height under its first spot. Not run here.

## The lesson

A field that a tool writes on every use can't also be the user's setting: once the user sets it, the tool must stop overwriting it.
