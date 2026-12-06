---
id: world/the-navmesh-lies-on-the-floor
title: "The navmesh lies on the floor, not a height cell above it"
area: world
kind: fix
status: queued
date: 2026-12-06
tasks: [G259]
tags: [navmesh, ai, recast, height, farm, float]
what: "Kees's demo review: the farm's animals float above the floor. Their navmesh points were y = 0.200 on a ground at y = 0 (probe in the farm demo), so every creature walking a navmesh stood one cell height (0.2 m) up."
why: "Recast stands a surface on the top of its height cell; a floor that lies on a cell boundary, as a ground at y = 0 does, comes out a whole cell high, any other floor up to a cell high. Detour's heights come from those cells."
how: "NavMesh::build and buildDynamic put each vertex of the built tiles (polygon corners and detail points) back on the highest level triangle under it within one cell (Ground in NavMesh.cpp). A tiled mesh keeps the triangles and does it again after obstacles rebuild tiles."
purpose: "Creatures and anything snapped to the navmesh stand on the ground they walk, in every game, at any floor height."
---
Test: AiNavMesh.TheMeshLiesOnTheFloorNotACellAboveIt (floors at 0, 0.07 and 1.3 m; built, saved and loaded, tiled, and a rebuilt tile).
Not fixed by this: a low step merged into the floor's polygon still reads as floor height when the detail mesh is off; that is Recast's simplification, not the cell offset.
Not yet seen on the PC. The rest of G259 (grassland, paths, mud) is still open.
