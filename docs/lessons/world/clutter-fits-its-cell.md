---
id: world/clutter-fits-its-cell
title: A room's clutter model is scaled to its 0.5 m cell when it is bigger than its rule
area: world
kind: fix
status: merged
date: 2026-11-16
tasks: [156k]
tags: [furniture, clutter, wfc, polygon town, procedural city, sizes]
what: "PC run 2026-11-15 21:20 (156j): 'furniture size: SM_Prop_Plant_02 is 0.72 x 0.71 m, its rule says 0.45 x 0.45' (the one of 30 still off)."
why: "156j fitted the furniture rules to their models' size, but the plant is clutter (ClutterRule): it fills one 0.5 m cell of the room's WFC grid, so its rule cannot grow; its model has to shrink."
how: "InteriorRules::models (TownRules.cpp and rules/town_rules.json): SM_Prop_Plant_02 at scale 0.62, 0.45 x 0.44 m and 0.89 m high, as the heater, laundry bin and pet bowl before it."
purpose: "Any clutter model from a pack: fit the model to the cell (a ModelFit scale), not the cell to the model."
source: "156j PC run log (task156k-ev-log.txt), khy_model_info"
settings: []
proof: [showcase/3d-gameplay/task156k/]
related: [world/furniture-plans-take-the-models-own-size]
---

## What happened

The living rooms' corner plant was 27 cm wider than the spot the room's dressing gave it.

## The fix

A ModelFit for SM_Prop_Plant_02 in the town rules (both the defaults and the JSON file).

## How to check it

Run log: `furniture sizes: 30 models checked against their rules, 0 off by more than 12 cm`.

## Lesson

Two kinds of rule, two fixes: a furniture rule can take its model's size; a grid cell can't, so the
model gets the cell's.
