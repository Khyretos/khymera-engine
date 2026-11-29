---
id: world/kit-pieces-fit-one-module
title: A modular wall piece two modules wide is swapped or fitted to one, never placed as it is
area: world
kind: fix
status: merged
date: 2026-11-16
tasks: [156k]
tags: [modular kit, polygon office, windows, glass, procedural city, synty, clipping]
what: "PC run 2026-11-15 21:20 (156j): on the office towers' upper floors, dark window frames floated outside the glass, the walls between read as open glass, and frames stuck out past the corners (task156k-ev-walk-04/06/07)."
why: "kitModel fitted a wall to the kit's 2.5 m module only when its file was 2 to 3 m wide. POLYGON Office's wide window (SM_Bld_Wall_*_Window_03) and its lobby glass (SM_Bld_Wall_Glass_Large_01) are 5.00 m (khy_model_info on soucouyant), so they went in unfitted: each ran 2.5 m past its module, over its neighbour and out past the building's corner."
how: "TownDresser::kitModel: a wall piece wider than 3.5 m in an office set is replaced: the wide window by the set's one-module window, a glass door by the centre's Shops door (its doorway would be squeezed); plain glass is fitted to the module (its mullions stay at its ends). Each swap or fit logs 'kit: <role> in set <n> is 5.00 m wide (two modules)'."
purpose: "Any modular kit from a pack: check each piece's width against the grid before placing it, and pick a piece of the grid's size, rather than trusting names (a _03 can be a double)."
source: "156j PC walk frames and khy_model_info --parts (task156k-ev-model-info.txt)"
settings: []
proof: [showcase/3d-gameplay/task156k/]
related: [world/buildings-from-a-grammar-on-the-kit-grid]
---

## What happened

The top floors of the inside walk's office tower looked like glass boxes with window frames hanging in
the air outside them.

## The fix

`demos/crowd_demo/src/TownDresser.cpp` `kitModel`: the two-module check before the usual fit.

## How to check it

Run log: `kit: wide window in set 1 is 5.00 m wide (two modules): its one-module piece instead` (and set
2, 3). top-floor-frames.png: frames sit in their walls, no frame outside the glass or past a corner.

## Lesson

Measure the pack. A grid that assumes every piece is one module will place a double as an overlapping
double.
