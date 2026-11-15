---
id: world/each-technique-in-its-place
title: "Each world technique in its place, working as one; fixed during play"
area: world
kind: direction
status: open
date: 2026-11-15
tasks: [163, 164, 165, 162, 156]
tags: [procedural, voxels, marching-cubes, dual-contouring, clipmaps, wfc, dungeons, femfx, deformation, performance]
what: "Kees wants grand worlds from several techniques, each used where it is strongest, combined so the result is one cohesive world."
why: "Every technique has its strength (voxels for creating land, marching cubes or dual contouring for smooth or sharp surfaces, clipmaps for terrain detail far away, WFC for seamless buildings and cavern walls, FEMFX for breaking), but mixed carelessly they give seams, two material systems and frame hitches."
how: "Generate the world at start or ahead of time on workers. During play the world is fixed and only deforms where it is marked deformable, in the way that part was made: voxel cells edit, a marching-cubes chunk re-meshes, a FEMFX patch breaks. Share one material system and matching edges between the parts. Performance first: every technique has a cost budget and its settings. ML papers inform the research only; no runtime ML by default."
purpose: "Planning any world feature: pick the technique for that part, say how it hands data to its neighbours, and keep play-time work to the deformable parts."
kees: "all these algoritms have an x factor i want but they need to be used in specific parts and locaitons ... but the thing is making it cohesive. ... generating worlds at start is not a problem but during gameplay the world should be set and done and only accept deformation depending on how it is made of course"
source: Kees 2026-11-15 01:41 UTC
related: [world/rules-per-kind-of-generation, world/no-seams-between-placed-pieces]
---

## Lesson

One world, many techniques: each part made by the technique that suits it,
built before play, and changed during play only where it was made to change.
