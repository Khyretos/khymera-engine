---
id: world/scatter-grows-in-clumps
title: "Scattered plants grow in clumps that share a facing and a size, and keep a spacing"
area: world
kind: technique
status: queued
date: 2026-12-05
tasks: [rule]
tags: [terrain, scatter, foliage, grass, clumps, voronoi, spacing, world building]
what: "Kees, 5 Dec: check the shared papers for better foliage placement (Ghost of Tsushima's grass, GDC 2021, among them)."
why: "terrain.scatter put one thing per jittered grid cell, each with its own random turn and size: even noise, unlike real ground, where plants grow in patches of one family and trees keep their crowns apart."
how: "ScatterRule clump (metres), clumpPull and clumpLook: the ground is split into Voronoi cells round jittered centres (3 x 3 neighbourhood, hashed from the seed); each point is drawn towards its cell's centre and takes on its cell's facing and size. spacing rejects a point closer than that to one already kept (a hash grid of spacing-wide cells). Lua: terrain.scatter{clump = 8, clumpPull = 0.7, clumpLook = 0.6, spacing = 3}. With clump = 0 the old placements are unchanged."
purpose: "Any procedural placement: give groups shared traits (clumps) and real things room (spacing), the cheap way to make a field read as grown, not sprinkled."
kees: "Please check if any of these tips help with algorithms, like better foliage placements."
source: "Ghost of Tsushima procedural grass, GDC 2021 (Voronoi clumps; blades take the clump's facing, height and colour). Runions, Lane and Prusinkiewicz 2007 for competition for space."
related: [world/clutter-fits-its-cell]
---

## Lesson

Plants grow in families and keep their distance: give scattered things clumps and a spacing, not even noise.

## Proof

tests/test_terrain.cpp ScatterGathersIntoClumpsAndKeepsItsSpacing: clumped neighbours under 0.75 of the even grid's
distance, things within 0.5 m share a facing, no two spaced things closer than 3 m. The look in a game is [theory] until
a PC run (biomes demo).
