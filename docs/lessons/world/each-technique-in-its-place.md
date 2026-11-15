---
id: world/each-technique-in-its-place
title: "Each world technique in its place, one world made of layers"
area: world
kind: direction
status: queued
date: 2026-11-15
tasks: [163, 164, 165, 162, 156]
tags: [procedural, voxels, marching cubes, dual contouring, clipmaps, wfc, dungeons, femfx, seams]
what: "Many world algorithms (voxels, marching cubes, dual contouring, clipmaps, WFC, dungeons, FEMFX) each do one thing well; used side by side they give seams and a world that does not hang together."
why: "Each algorithm made on its own invents its own grid, materials and randomness, so where two meet the shapes, textures or lighting jump."
how: "Build the world as a stack of layers, each by the technique best at it: recipe, heightfield land, sparse voxel volume only where needed, meshes from the volume (marching cubes soft, dual contouring sharp, greedy for blocks, Transvoxel between levels), kit structures by WFC and the grammar, then deformation only in marked zones. Later stages read earlier ones, never the other way round. Share one grid (cell size divides the kit module), one material id table (terrain layer = voxel material = kit surface, world-space texturing) and one seed tree hash(worldSeed, stage, chunk). One owner per spot: the hand-over between owners is where seams are fixed, once."
purpose: "Any procedural world or level: decide which technique owns each place, and make the shared grid, materials and seeds first."
settings:
  - name: volume cell size
    default: 0.5 m
    does: divides the Synty 2.5 m x 3 m module; chunk = 32 cells = 16 m (plan value, P1 measures)
  - name: clipmap level spacing
    default: cell x 2^k
    does: far land lines up with near chunks
proof: ["Plan only so far: docs/PROCEDURAL_WORLDS.md. Proof comes with P1 (same seed same mesh, chunk borders match bit for bit)."]
kees: "all these algoritms have an x factor i want but they need to be used in specific parts and locaitons ... but the thing is making it cohesive."
source: Kees 2026-11-15 01:41 UTC, task 163
related: [world/rules-per-kind-of-generation, world/buildings-from-a-grammar-on-the-kit-grid, world/terrain-holes-and-control-maps]
---

## Lesson

1. **The land decides the shape, WFC decides the look.** The voxel field says which cell corners are
   solid; a dual-grid WFC only picks which kit piece dresses that corner pattern (Stålberg, Bad North).
   So cavern walls and cliff kits always follow the ground.
2. **Write in order:** land, carve (caves, dungeons), pads (building ground), mesh, dress, bake. A
   building writes its pad into the field before meshing, so it never floats or sinks.
3. **One owner per spot:** heightfield, volume chunk or structure. Where a volume takes over, the
   heightfield gets a hole (drawn and collision holes match, see world/terrain-holes-and-control-maps)
   and the volume samples the same height function, so the surfaces meet exactly.
4. **Deform only where marked, in the piece's own way:** voxel zones edit cells and re-mesh one chunk;
   brittle pieces fracture; bendy things wake as a FEMFX patch built straight from voxel cells.
5. **ML papers are ideas, not runtime:** take the classic idea behind them (seam pieces, aligned UVs,
   coarse voxels plus a style example) and reimplement it.

Mistake to avoid: giving each algorithm its own grid size, texture mapping or random generator. That is
where the seams Kees saw come from.

During play the world is fixed and only deforms where it was marked deformable, in the way that part was made (voxel cells edit, a marching-cubes chunk re-meshes, a FEMFX patch breaks); generation runs at start or ahead of time on workers (Kees 2026-11-15 01:41).
