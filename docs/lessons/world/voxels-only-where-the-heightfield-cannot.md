---
id: world/voxels-only-where-the-heightfield-cannot
title: Voxels only where the heightfield can't, and chunks that meet bit for bit
area: world
kind: technique
status: merged
date: 2026-11-15
tasks: [164]
tags: [voxels, marching-cubes, dual-contouring, caves, terrain, procedural, worker]
what: Kees wanted caves, overhangs and diggable ground as a first, simple voxel feature, with 0.5 m cells by default and a 0.25 m example to see the difference.
why: A heightfield has one height per spot, so it can't make a cave, a ledge or a hole dug sideways; voxels everywhere would cost far too much memory and meshing.
how: Keep the terrain as the land, put a voxel world only where it can't (a round hole cut in the terrain, the voxels following its heights), make it at the start on workers, and change it only inside deformable zones; see the body.
purpose: Caves, cliffs with ledges, cut-stone ruins and plots the player digs and builds in, set into a normal heightfield land.
settings:
  - name: cell
    default: 0.5
    range: 0.1 to 4 metres
    does: Metres between points. 0.25 m is about four times the triangles and time of 0.5 m (not eight, because empty and full chunks cost nothing).
  - name: mesher
    default: smooth
    range: smooth, sharp, nets, blocks
    does: Marching cubes for soft ground, dual contouring for cut stone (keeps corners), surface nets (fewer triangles), greedy blocks.
  - name: sink
    default: 0
    range: 0 to 1 metres
    does: How far the voxel ground drops under the terrain at the world's edge, so the join hides under it. 0.05 is enough when the hole is a little smaller than the world.
  - name: deformable
    default: nowhere
    range: true, or a list of boxes
    does: Where digs and builds may change the world; elsewhere it stays as made.
  - name: uploadsPerFrame
    default: 6
    range: 1 to 64
    does: Finished chunks drawn and given collision each frame; more appears sooner, fewer keeps every frame short.
proof: [tests/test_voxels.cpp, tests/test_script_voxels.cpp, demos/voxel_demo/scripts/voxels.lua]
---

## What happened

Task 164 (procedural worlds phase P1): the engine had only a heightfield.
Kees asked for an initial voxel feature and a demo, one round, "worked out
more later".

## The fix

`khy/VoxelField.h` (2 bytes a point: a signed distance in sixteenths of a
cell and a material; chunks of 32³ points; an all-air or all-ground chunk
keeps nothing), `khy/Isosurface.h` (marching cubes, dual contouring, surface
nets, greedy blocks), `voxel.*` in Lua on worker threads with one mesh and
one static Jolt body per chunk, the editor's Voxels view, and the voxel demo.

What made it work:
1. **Positions from whole-number point coordinates plus a fraction.** The
   first dual meshes were not watertight across chunks: each chunk worked
   in its own coordinates and rounding differed by a bit. Building every
   vertex as `origin + (globalPoint + t) * cell` makes neighbours agree to
   the last bit (`Voxels.ChunksMeetBitForBit`).
2. **Each chunk reads two extra points on every side** (37³), so the
   meshers that need a neighbour cell (dual contouring, nets) see the same
   cells their neighbours see.
3. **The marching cubes table is built, not copied**: marching squares on
   each of the cube's faces gives the edge loops (the diagonal case picks
   the one that keeps the solid corners apart), windings from the loop's
   normal against the outward direction. A test checks every one of the
   256 cases closes.
4. **The top layer is at least one cell deep**, or a ray hits the soil under
   a grass layer thinner than the points can show.
5. **Edits kept in world units**, so the same holes replay at another cell
   size (`voxel.regenerate{cell = 0.25}`).
6. **The terrain hole a little smaller than the voxel world** with the
   voxel ground sinking a few centimetres at its edge: the terrain covers
   the join. The hole follows the terrain's grid, so its rim is in steps;
   the voxel grass is a flat colour, the terrain's is textured, so the
   steps still show as a colour edge (next round: textured materials).
7. **vertex uv must stay 0** on a DynamicMeshRenderer: it picks the albedo
   texture, so writing the material there drew every voxel cream.

## How to check it

`khy_tests --gtest_filter=Voxels.*:ScriptVoxels.*` (15 tests: table
complete, same seed same world, every mesher watertight, chunks meet bit
for bit, zones respected, edits replay, raycast, sharp keeps corners, cost
of 0.5 m against 0.25 m). `KHY_OPTION_DIGBENCH=50 ./khy demo voxel` logs
what a dig costs on the main thread and how long its re-mesh takes.

## Lesson

Keep the heightfield as the land and put voxels only where it can't go
(caves, ledges, dig zones), made at the start and changed only where marked
deformable. Build every vertex from global integer point coordinates so
chunks meet exactly, and start at 0.5 m cells: 0.25 m costs about four
times as much.

## Soucouyant result (2026-11-15)

Merged with 164 (PC batch 19, HEAD f528ea86, 3019 pass). Still open, at the bottom as 164b: re-meshing a dig in the hill takes 12-24 ms against the 0.5 ms goal; the dig bench measured 0 digs; 0.25 m voxels cost about 3-6x; the grass edge shows at the hole.
