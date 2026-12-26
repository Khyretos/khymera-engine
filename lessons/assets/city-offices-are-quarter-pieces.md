---
id: assets/city-offices-are-quarter-pieces
title: POLYGON City's office files are a quarter of the tower; four turned copies make it
area: assets
kind: fix
status: merged
date: 2026-11-15
tasks: [156h, 162b]
tags: [synty, polygon city, offices, modular, pivot, buildings, world builder, town]
what: "The world builder's and the town's offices stood as two loose glass walls meeting at a right angle. Each POLYGON_City_SourceFiles office file (SM_Bld_OfficeSquare_01, SM_Bld_OfficeOld_Large_01, their Base, Floor and Roof) holds one quarter: two walls and a corner, from the pivot out to +x and -z, the pivot at the tower's middle."
why: "A tower read as broken scenery; probing the file first (khy_model_info --parts --scene) told it apart from a loader fault in one run."
how: "Place four copies by their pivot, not by their bounds, turned 0, 90, 180 and 270 degrees, and the roof quarters on top of them. The files are centimetres (scale 100 is life size, a 30 m tower): the town uses 60 (an 18 m tower inside the planters), the world builder fills 80% of its lot."
purpose: "Any modular building delivered as quarters or corner pieces: check where the pivot is and how far the bounds reach before placing by bounds."
source: "soucouyant probe 2026-11-15 (task156g-office-probe.txt): one mesh each, unit 0.01 m, bounds 0..0.15 x 0..0.30 x -0.15..0 (file units); town-seed7-after.png from task 162b"
settings:
  - name: kOfficeScale (demos/crowd_demo/src/TownLayout.cpp)
    default: 60
    range: "100 = life size (a 30 m tower)"
    does: the town's office size
proof: [showcase/3d-gameplay/task156g/]
related: [assets/probe-before-guessing-asset-conventions, world/buildings-from-a-grammar-on-the-kit-grid]
---

Seen from one side a single quarter is a corner of two walls with no roof, base or far walls:
exactly what town-seed7-after.png showed. Code: demos/crowd_demo/src/TownLayout.cpp (Block::Tower,
keepPivot pieces, roofs stackOn their quarter), demos/wfc_demo/scripts/wfc_world.lua (the office lot:
`models.spawn` by pivot four times). The Base and Floor quarters (4 m and 3 m high) are not used yet:
they would let a tower be built storey by storey (Base, n x Floor, Roof) for varied heights.
Check: a still of each kind of tower from the street and from above shows four walls and a roof.

## Soucouyant result (2026-11-15)

Merged with 156h (PC batch 17, HEAD 3e7b40c5, 3002 pass): the offices are closed towers. Still open (156i): the old-office roofs read as four tiles with four pyramid peaks in a pinwheel, and the glass walls show dark blotches.
