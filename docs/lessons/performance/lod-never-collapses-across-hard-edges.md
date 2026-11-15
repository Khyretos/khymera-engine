---
id: performance/lod-never-collapses-across-hard-edges
title: Levels of detail never collapse across a hard edge
area: performance
kind: fix
status: merged
date: 2026-11-15
tasks: [194]
tags: [lod, synty, low-poly, flat shading, normals, shadows, meshoptimizer, detail distance]
what: "Every Synty asset (worst in the dungeon top view) showed a faceted triangle look, odd shading and shadows and LOD pops. The automatic levels simplified by shape only, so a far triangle got the normal and palette UV of another face."
why: "Flat-shaded low-poly art stores every face with its own normals and its own palette colour. Handing a face its neighbour's normal lights it wrongly (big lit or dark triangles) and its neighbour's UV paints it the wrong colour; the shadow passes draw the same level, so the shadows changed shape too. It reads as broken models, not as an optimisation."
how: "kke::buildLodChain now uses simplifyIndicesKeepSeams (engine/src/MeshLod.cpp): corners equal in EVERY attribute become one vertex, everything else stays a seam that meshoptimizer never collapses across, and normals and UVs weigh in on where it collapses (meshopt_simplifyWithAttributes, no Permissive, no Prune). Flat-shaded parts hardly simplify any more, so they keep their full mesh: right for low-poly art, which is cheap anyway. Smooth parts (characters, dense scans) still get their levels, also when stored unwelded. The level files carry their own version (kLodVersion in ModelCache.cpp), so old levels are rebuilt and loaded models stay cached. The shape-only simplifyIndices stays for ray tracing and the big crowds, where nobody sees the shading. graphics.lodBias's default went from 1.0 to 2.0 (full detail out to twice the distance; presets Low 1.0, Medium 1.5, High 2.0, Ultra 3.0), the Settings slider reaches 4, and games can set it with models.lodBias()."
purpose: "Any automatic simplification of art with hard edges or texture islands (low-poly packs, hard-surface props): keep the seams, or the far copy looks like a different, broken model. Check a pack's levels with a flat-shaded test mesh, not a smooth sphere."
kees: "i see a lot of clipping and lod changes for example the top view of the dungeon genrator has this weerd triangle look and weird shadows, this is true for all synty assets btw ... we need to support the higher detailed lod from higher distances as a default and make it changeable"
source: Kees 2026-11-15 11:20
settings:
  - name: graphics.lodBias (Settings > Graphics > Detail distance; models.lodBias in Lua)
    default: 2.0
    range: 0.25 to 4
    does: how far full detail reaches before a simpler level takes over; above 1 farther, below 1 sooner
  - name: graphics.autoLod (Simpler far models; KKE_LOD=0 for a comparison)
    default: "true"
    range: "true or false"
    does: automatic levels of detail on or off
proof: [showcase/3d-gameplay/task194/]
related: [assets/probe-before-guessing-asset-conventions]
---

## What happened

Kees saw a weird triangle look, odd shadows and LOD pops on all Synty assets, worst in the dungeon generator's top
view (the whole level is far from the camera there, so every piece used a simpler level). The cause was in the
automatic levels: `simplifyIndices` built a "shadow" index list that treats every corner at one position as one
vertex and simplified with `meshopt_SimplifyPermissive`, so collapses crossed every hard edge and the remaining
triangles pointed at corners of other faces. On a faceted test rock (1280 triangles, palette bands like a Synty
atlas) the old level 2 kept 320 triangles and drew big wrongly lit patches; the new level keeps the full 1280.

## The fix

`simplifyIndicesKeepSeams` (engine/src/MeshLod.cpp), used by `buildLodChain` (engine/src/LodChain.cpp): weld only
corners that are identical in every attribute (pointing at the first such original vertex), then
`meshopt_simplifyWithAttributes` with normals and UVs weighted 0.5 and no Permissive flag, so seams hold.
`kLodVersion` in engine/src/ModelCache.cpp makes old level files miss. Detail distance default 2.0 (was 1.0).

## How to check it

`kke_tests --gtest_filter='LodChain.*:MeshLod.*:ModelCache.*:EngineSettings.*'`:
`LodChain.FlatShadedPartKeepsEveryFacesOwnNormalsAndUvs` fails with the old simplification (corners with another
face's normal and colour) and passes now; `LodChain.UnweldedSmoothPartStillSimplifies` shows smooth parts still get
levels. On the PC: the dungeon top view before and after (TEST-194.md).

## Lesson

Never simplify a mesh by position alone when its corners carry hard normals or texture islands: the far copy then
borrows its neighbours' shading and colour. Keep the seams, and accept that low-poly art keeps its full mesh.

## Soucouyant result (2026-11-15)

Merged in PC batch 29 at d69d5d42 (3093 pass, 0 warnings). The after pictures on soucouyant are still to come (task 194).
