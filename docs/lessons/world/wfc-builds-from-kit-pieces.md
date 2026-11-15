---
id: world/wfc-builds-from-kit-pieces
title: Wave Function Collapse builds worlds from kit pieces
area: world
kind: technique
status: merged
date: 2026-11-14
tasks: [162]
tags: [wfc, procedural, dungeon, town, kit, worker]
what: Kees wants dungeons, town blocks, rooms and clutter made from Synty kit pieces, different every seed, without hand-placing them.
why: Hand-made levels run out; a game needs many places that still fit together and are all reachable.
how: Label each piece's sides, give weights and a symmetry, add a path constraint with the pieces' real exits, solve on a worker; see the body.
purpose: Any grid of pieces that must fit their neighbours - corridors, roads, rooms, props on shelves, voxel terrain.
settings:
  - name: weight
    default: 1
    range: 0 or more, per piece
    does: How often the piece is picked; shared by its turned copies.
  - name: symmetry
    default: X
    range: X, half, rotate, rotateflip
    does: Which turned and mirrored copies are made (1, 2, 4, 8 on a square grid).
  - name: path.exits
    default: every side
    range: direction names per piece
    does: Which ways a piece really opens, so a corridor running past a room's wall is not a way in.
  - name: maxBacktracks
    default: 5000
    range: 0 or more
    does: How many choices may be undone before the try restarts with a new seed.
proof: [tests/test_wfc.cpp, tests/test_script_wfc.cpp, demos/wfc_demo/scripts/wfc_world.lua]
---

## What happened

Task 162: the engine had no general way to build worlds from pieces. The
procedural city (156) and the dungeon (133) placed everything by hand-written
rules.

## The fix

`kke/Wfc.h` (the solver: entropy pick, AC-4 support counts, a trail so a
choice can be undone, backtracking, restarts with derived seeds, step mode),
`kke/WfcModels.h` (tile sets with side labels and symmetry, the overlapping
model, count and path constraints), `kke/WfcRecipe.h` (a problem as data),
`wfc.*` in Lua, the editor's Wave Function Collapse view, and the world
builder demo.

What made the layouts good, not just valid:
1. **Side labels, one letter each** ("f" open, "w" wall, "r" road, "s"
   pavement). A side fits the other read backwards; one letter fits itself.
2. **A ring of fixed rock round the grid** (border = "rock"), so no corridor
   runs into the edge of the world.
3. **The path constraint with exits**: without exits, a corridor next to a
   room's wall counted as connected; with them, every room is really
   reachable from the entrance.
4. **Counts for the feel** ("at least 8 room blocks", "at most 2 crossings",
   "1 to 3 parks"): weights alone drift from seed to seed.
5. **Blocks of 3 x 3 cells per piece**: corridors one cell wide with real
   walls, rooms that merge into halls.

## How to check it

`./kke_tests --gtest_filter='Wfc*:ScriptWfc*'`: same seed same result, every
neighbour allowed, fixed cells, borders and masks hold, the path connects its
ends (and without it the floor falls apart in most seeds), counts hold, hex
and cube grids solve, the overlapping model only makes the sample's patches,
a job on a worker gives the same grid as the main thread.

## Lesson

Describe pieces by their sides, not by lists of neighbours, keep the border
closed, and say what must be reachable with real exits: then any seed gives
a place that fits together and can be walked, and it runs on a worker so the
frame never waits.

## Soucouyant result (2026-11-15)

Merged at 87603da2 (GCC 16 strict, 2966 pass, 0 fail). Generation bench:
dungeon 0.76 ms median, town block 0.12 ms. Still open: a 0-2 fps hitch when
reseeding, and the dungeon overview is near black.
