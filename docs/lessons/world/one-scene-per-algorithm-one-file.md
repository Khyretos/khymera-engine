---
id: world/one-scene-per-algorithm-one-file
title: One scene file per algorithm, built through a context that takes it all away again
area: world
kind: technique
status: merged
date: 2026-11-15
tasks: [165]
tags: [procedural, showcase, demo, docs, examples, terrain, voxels, wfc, dungeon, city, lua]
what: Kees wanted one demo that holds every world-building algorithm, a scene per algorithm with several small demos in each, whose code later becomes the docs examples and the base for the engine's API.
why: Eleven algorithms in one script turn into a tangle nobody can read or lift into the docs, and demos that leave things behind (bodies, lights, a terrain, a worker job) break the next one or run out of a per-script budget.
how: One Lua file per scene (scene_NN_name.lua) that only puts a table in shared.worldScenes; a frame script builds one small demo at a time and hands it a ctx through which everything is made (ctx.voxel, ctx.terrain, ctx.put, ctx.box, ctx.wfc, ctx.gen ...), so leaving a demo removes exactly what it made; see the body.
purpose: Every algorithm shown several ways, readable on its own, liftable into docs/ as an example, and safe to switch between in any order.
settings:
  - name: TOUR
    default: "off"
    range: seconds per small demo
    does: Runs every small demo of every scene in turn with its action once halfway; the test run, the benchmark suite (TOUR=4) and the videos use it. It logs a done line at the end.
  - name: PER_FRAME
    default: 48
    range: 1 to a few hundred
    does: Queued pieces (ctx.later) placed per frame, so a dungeon's 700 pieces or a town's modules never cost one long frame.
  - name: camera.range
    default: 400 (the engine's own default is 100)
    range: 10 to 20000 metres
    does: The frame raises it to 2.5 times the overview's distance; at 100 m an overview from 200 m up shows only sky (the same cause as 162d's black dungeon).
proof: [demos/worlds_demo/scripts/worlds.lua, demos/worlds_demo/README.md, tools/benchmarks/suite.yaml]
---

## What happened

Task 165 (2026-11-15): after the voxels (164), WFC (162), the generators
(170) and the city (156) existed, Kees asked for one showcase "that has
them all", each scene an algorithm with different demos inside, to be
explained in the docs later.

## The fix

`demos/worlds_demo`: eleven scene files (land, voxels, marching cubes,
dual contouring, far land, WFC tiles, WFC from a sample, dual-grid kits,
dungeon, city grammar, deformable zones), 37 small demos. Each file only
registers a table; `worlds.lua` builds the chosen demo through `ctx` and
clears it before the next. Heavy work goes to workers (`ctx.wfc`,
`ctx.gen`, voxel worlds fill by themselves) and the frame is told when a
result changes the view (`ctx.reframe`). An action that changes a knob
writes `ctx.memo` and calls `ctx.rebuild()`, so the knob survives the
rebuild.

## Gotchas found on the way

- A script may own 2000 bodies: draw a map of glyphs as one box per run of
  the same glyph along a row (`ctx.glyphs`), not one per cell. The city's
  wall modules hit the cap too (5092 modules in the town): join modules of
  the same role that touch end to end, first along x then along z (1416
  boxes).
- A breakable structure only falls when its parts are cut (`chunk`) and the
  blast is strong: a leg of whole wood with impulse 600 broke 0 joints;
  chunk 0.3 and impulse 4e6 (the collapse recipe's figure) broke 12 and
  brought the tower down.
- Hex grids name their directions `+q -q +r -r +q-r -q+r`: a `turned` rule
  written for a square grid ('+x') is refused there.
- Generator placements in Lua carry `pack = ""` for the city's pieces: treat
  an empty pack as none and look the name up in POLYGON_City and
  POLYGON_Town.
- Saving a scene file while the game runs reloads it; the frame notices the
  new table and builds the current demo again (and a running test tour
  restarts, so don't edit scripts during a recorded run; run tours from a
  copy with `KHY_SCRIPTS_DIR`).

## Proof

Cloud: the tour of all 37 small demos runs to "worlds tour: done" with no
script error (lavapipe, no Synty packs, no sound library). Look check and
frame times on soucouyant: TEST-165.md.

## Soucouyant result (2026-11-15)

Merged with 165 (PC batch 24, HEAD 4169fff0, 3072 pass); benchmark 775 fps, slowest 1% at 244. Open in 165b: the city scene hits the 2000-models-per-script limit, Vulkan validation errors on scene switches, the tour does not quit, first-build hitches of 260 and 182 ms.
