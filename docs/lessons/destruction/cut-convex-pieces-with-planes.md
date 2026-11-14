---
id: destruction/cut-convex-pieces-with-planes
title: Cut a convex piece with planes, not voxels
area: destruction
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [fracture, voronoi, clipping, performance]
what: Voxel cutting cost about 25 ms a piece and made crumbs 30% too big.
why: Cheaper and more exact pieces.
how: "A Voronoi cell is convex: clip it with planes; see the body."
source: thread lesson file destruction/lesson4.md
---

## The lesson as written by its thread

Problem: breaking a rigid piece into smaller ones by voxelizing it, cutting the tets and rebuilding hulls cost about 25 ms per piece, and the voxels made the crumbs about 30% too big.

Fix: the piece is convex (it is a Voronoi cell), so cut it directly.
1. Take its hull as faces (Jolt ConvexHullBuilder).
2. Scatter N seed points inside it.
3. For each seed, clip the solid by the bisector plane against every other seed (Sutherland-Hodgman per face, then close the cut with a cap polygon sorted by angle round its middle).
4. Volume and centre come from tets fanned from one corner.

The result is exact, costs microseconds per piece, and each piece is drawn as the hull it collides with.

Test it: a box's hull is 12 outward triangles with the box's volume; crumbs' total volume is within 30% of the piece's; taking pieces together leaves the same wall as taking them one by one.

Also learned: a first-use lazy init (decal textures, 94 ms) shows up as a "first shot" hitch. Warm it at load.

From the thread lesson file destruction/lesson4.md.
