---
id: performance/flat-shaded-lods-pick-the-closest-normal
title: Flat-shaded levels of detail pick each corner's closest normal
area: performance
kind: fix
status: merged
date: 2026-11-15
tasks: [194b]
tags: [lod, synty, low-poly, flat shading, normals, crowd, performance, detail distance, meshoptimizer]
what: "After task 194 the crowd town (./khy demo crowd, 51k rigid copies) fell from 134 to 33-39 fps on the RX 9070 XT: GPU 6.5 -> 21 ms, about 3x the triangles."
why: "194 kept every normal seam, and in flat-shaded art every edge is a normal seam, so Synty pieces kept their full mesh in every level. On top of that the detail distance went from 1.0 to 2.0, which puts about four times as many copies at full detail in a big, even scene (copies inside a radius grow with its square)."
how: "Flat-shaded parts whose seam-keeping level is not 25% cheaper get khy::simplifyIndicesFaceted (engine/src/MeshLod.cpp): weld corners by position plus palette colour (UV within 1/256), never by normal, simplify that (colour borders stay seams), then give every corner of each triangle left the original corner at that point whose normal is closest to the triangle's own face. A level with more than 3/10/20% of its area lit more than 20/30/40 degrees off (levels 1/2/3) on top of the art's own smoothing is not used (round 2: measuring against the face normal alone refused every auto-smoothed Synty prop). And graphics.lodBusyCopies (10000): above that many copies the detail distance shrinks by sqrt(limit / copies), never below 1.0, so a dungeon keeps 2.0 and the town draws as at 1.0. Level files moved to kLodVersion 2."
purpose: "Simplifying low-poly or hard-surface art: the normal seams are not real boundaries, the colour borders are. Weld by what must not bleed (colour), and choose the normals afterwards per triangle from what the point already has. And any 'more detail further away' default needs a cap that scales with how many copies a scene has."
kees: "Performance is key; every effect stays tunable."
source: TASKS.md 194b (2026-11-15 14:52, from the 194 PC run)
settings:
  - name: graphics.lodBusyCopies (Settings > Graphics > Busy scenes)
    default: 10000
    range: 0 (off) to 10000000
    does: above this many model copies the detail distance shrinks with the square root of the count, down to 1.0
  - name: KHY_LOD_FACETED=0, KHY_LOD_BUSY=<copies>
    default: "unset"
    range: "developer switches"
    does: 194's state (no faceted levels) and the busy-scene limit, for A/B benches
proof: [perf/task194b-crowd/, showcase/3d-gameplay/task194b/]
related: [performance/lod-never-collapses-across-hard-edges]
---

## What happened

Task 194 fixed Synty's far "triangle look" by never collapsing across a normal or UV seam. In flat-shaded art every
edge is a normal seam, so those pieces stopped simplifying at all, and the default detail distance doubled at the same
time. The dungeon got faster (fewer pops, cheaper shadows), but the crowd town, which draws 51k rigid Synty copies,
dropped from 134 to 33-39 fps.

## The fix

- `khy::simplifyIndicesFaceted`: the far level of a flat-shaded part is simplified over corners welded by position and
  palette colour only. Collapses stay inside one colour area; a remaining triangle's corners are then picked, per
  corner, from the original corners at that point by the normal closest to the triangle's own. A merged flat face
  stays lit as itself, so 194's look (no wrongly lit or wrongly coloured triangles) holds.
- `khy::busySceneLodBias` with `graphics.lodBusyCopies`: detail distance 2.0 in normal scenes, shrinking towards 1.0
  in scenes with many copies.

## How to check it

`khy_tests --gtest_filter='LodChain.*:MeshLod.*:ModelCache.*:EngineSettings.*'`:
`LodChain.FacetedPartWithColourAreasGetsLevelsLitAsThemselves` (a faceted bumpy grid in four colour bands gets levels;
no triangle crosses a colour border; at most 3% of the area over the level's 20/30/40 degrees off), the 194 test with one colour per
face still keeps the full mesh, `LodChain.BusySceneShrinksTheDetailDistanceToOneAtMost`. On the PC: the crowd bench
before and after and the dungeon close-up (TEST-194b.md).

## Round 2 (2026-11-15)

The PC bench after round 1: 194b 18.2 ms (GPU 17.4), faceted levels alone no better than 194 (GPU 21.3), old 6.5 ms
GPU. The bench's LOD columns are the people's (BigCrowdModule), so "LOD counts unchanged" said nothing about the town's
models. Most Synty props are auto-smoothed, not flat: their corners carry smoothed normals, so "corner more than 20
degrees off its face" was true for the full mesh already and every faceted level was refused. Badness is now what a
level adds on top of each corner's own smoothing, the faceted pass is tried whenever the seam-keeping level falls well
short (not only when it gains under 25%), and the crowd bench reports the town's models (copies, triangles at full
detail and at the coarsest level, models with levels / kept whole / too small, detail distance now).

Measure the thing you changed: a bench column that looks like LOD may count a different system.

## Lesson

A hard-normal seam in low-poly art is not a boundary worth keeping; the colour border is. Weld by what must never
bleed, pick the rest per triangle. And a "more detail further away" default needs a cap that scales with the scene.

## Soucouyant result (2026-11-15)

Merged at 8442b680 (task 194b round 1): crowd GPU time 21 -> 17 ms (6.5 ms before 194); round 2 hunts the rest. Proof /media/development/Software/khymera-engine/showcase/3d-gameplay/task194b/.
