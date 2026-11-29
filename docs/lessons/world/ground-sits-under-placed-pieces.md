---
id: world/ground-sits-under-placed-pieces
title: The ground sits a little under the pieces placed on it
area: world
kind: fix
status: merged
date: 2026-11-15
tasks: [162, 162b]
tags: [ground, z-fighting, depth, tiles, kit, town, flicker]
what: "In the world builder's town the grass plane and the road and pavement tiles were at the same height; seen from above the whole block was striped with crawling triangles."
why: "Two surfaces at the same depth draw in either order per pixel (z-fighting). Kees, 2026-11-15: \"one should always place the plane something like 0.01 unit below it so that this clipping does not happen.\""
how: "The ground's top goes a gap under the pieces; the gap grows with the distance it is seen from (depth is coarser far away). C++ khy::groundGap / groundTop (khy/Ground.h), Lua physics.ground{top, viewDistance}. An invisible floor at the tiles' height keeps the walking height."
purpose: "Every base plane under kit pieces - grass under a town, a floor under floor tiles, a lot under paving, terrain under roads, water under a dock."
settings:
  - name: kGroundGap
    default: "0.02 m"
    range: "at least 0.01"
    does: The gap up to about 60 m away.
  - name: groundGap(viewDistance, nearPlane)
    default: "8 x viewDistance^2 / nearPlane x 2^-24, at least kGroundGap"
    range: "0.02 m (near) to about 0.06 m at 110 m, 0.29 m at 250 m"
    does: Eight steps of the 32-bit float depth buffer at that distance, near plane 0.1 m.
  - name: physics.ground viewDistance
    default: "0"
    range: "metres"
    does: The farthest the camera sees the ground from; the world builder's town uses 1.8 x the block's width.
proof: [tests/test_ground.cpp, demos/wfc_demo/scripts/wfc_world.lua]
---

## What happened

Kees ran the world builder's town on soucouyant with POLYGON_City: striped
triangles everywhere on the pavement and the road. The grass plane's top
was at y = 0, and the Synty road and sidewalk tiles lie at y = 0 too.
(The same run also showed no office buildings: those POLYGON_City meshes
come in centimetres and were placed at 1/100 size; they are now scaled to
fill their lot.)

## The fix

- `khy/Ground.h`: `kGroundGap` (0.02 m) and `groundGap(viewDistance,
  nearPlane)`, which grows the gap with the square of the distance (one
  depth step of a float depth buffer is about d^2 / near x 2^-24) and keeps
  eight steps of margin.
- Lua `physics.ground{width, depth, viewDistance, color}`: a static floor
  whose top sits that gap under `top`.
- The world builder's town: the visible grass is `physics.ground` with
  `viewDistance` = 1.8 x the block's width (about 0.06 m below); you walk on
  an invisible box at the tiles' height. The dungeon's floor tiles already
  sit on an invisible ground (no fight), and the city (task 156) can use
  `khy::groundTop` for its lots.

## How to check it

`./khy_tests --gtest_filter='Ground.*'` (the gap stays at least four depth
steps at every distance and near plane). Then `KHY_OPTION_SCENE=town
KHY_OPTION_SEED=7 KHY_OPTION_WALK=0 ./wfc_demo`: from above, no stripes on
the tiles, also while the camera moves.

## Lesson

Never put two faces at the same height: any plane under placed pieces goes
a little below them, and "a little" depends on how far away it is seen.

## Soucouyant result (2026-11-15)

Merged with 162b on soucouyant (PC batch 15, HEAD 679a709d, 2986 pass, 0 fail).
