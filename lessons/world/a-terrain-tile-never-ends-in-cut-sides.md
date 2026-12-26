---
id: world/a-terrain-tile-never-ends-in-cut-sides
title: A terrain tile never ends in cut sides
area: world
kind: fix
status: merged
date: 2026-11-15
tasks: [165b]
tags: [terrain, heightfield, edge, horizon, ground, sea, overview, demo]
what: The worlds demo's land scene showed its 256 m terrain tile as a floating block, its cut sides and skirts hanging over the sky (Kees, PC run of 165).
why: A heightfield ends where its grid ends; from an overview camera the edge and the 4 m skirts under it are in plain view, and nothing is beyond it.
how: terrain.create's new rim (Terrain::Noise::rim) eases the outer band down to the lowest height and runs it level along the very edge; a flat physics.ground plane (ctx.surround) just under that level carries the land on to the horizon in the grass colour; an island stands in water.sea over a sandy bed instead.
purpose: Any single terrain tile seen from far or above (a demo, a level, an editor overview); streamed land (terrain.stream) has no edges and needs none of this.
settings:
  - name: rim
    default: "0 (off); 0.45 rolling hills (24 m), 0.5 tall land (50-60 m)"
    range: 0 to 0.9 of half the size
    does: The band that falls to the lowest height; tall land needs a wider band or the fall reads as a cliff.
  - name: ctx.surround
    default: "4000 m square, top 0, viewDistance 300"
    range: Lua (worlds.lua)
    does: The flat ground round the tile, a gap under its level edge (khy/Ground.h) so they never fight in depth.
  - name: island sea
    default: "water.sea level 0.9, wind 5"
    range: Lua (scene_01_land.lua)
    does: The open sea to the horizon round the island, over a sand-coloured bed.
proof: [engine/src/Terrain.cpp, engine/src/ScriptTerrain.cpp, demos/worlds_demo/scripts/scene_01_land.lua, demos/worlds_demo/scripts/worlds.lua, docs/TERRAIN.md]
---

## What happened

Task 165's land scene builds a 256 m heightfield for each small demo. On
soucouyant the overview showed the tile like a cake on a plate of sky: its
sides cut straight down, the skirts under them, nothing round it.

## The fix

1. `terrain.create { rim = 0.45 }`: after the noise (and an island or a plain),
   the outer band of the tile, by the square distance from the middle, is eased
   down to 0 with a smoothstep; the last 3% of the half size is level at 0.
2. `ctx.surround(color)` in the worlds frame: a 4 km `physics.ground` plane in
   the grass layer's colour, its top a small gap under 0 (the ground-sits-under
   rule), so the level edge meets it and the land goes on.
3. The island already falls to 0 at its coast: it now stands in `water.sea`
   (out to the horizon round the camera) over a sand-coloured plane.

(The first try, rim 0.15, eased 24 m hills down over 19 m: steeper than the
rock slope, so the edge read as a rock cliff in the cloud picture. 0.45 and 0.5
make it a gentle fall into the grass.)

## How to check it

`KHY_OPTION_SCENE=land ./khy demo worlds`, then 1-4 for the four small demos:
from the overview no tile edge shows; the hills ease down into flat grass.

## Lesson

A heightfield tile has an end; if the camera can see it, give the land
somewhere to go: ease its edge down to a level and lay ground (or sea) round
it to the horizon.

## Soucouyant result (2026-11-15)

Merged in PC batch 29 at d69d5d42 (3093 pass, 0 warnings): worlds_demo at 716 fps with 0 Vulkan validation errors, the tour closes by itself; one first-build hitch of 238 ms remains. Pictures /media/development/Software/khymera-engine/showcase/3d-gameplay/task165b/.
