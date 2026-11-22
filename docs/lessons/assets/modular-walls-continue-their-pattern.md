---
id: assets/modular-walls-continue-their-pattern
title: Modular wall pieces map their tiling texture so the pattern runs on over the joints
area: assets
kind: fix
status: merged
date: 2026-11-15
tasks: [156f]
tags: [synty, textures, uv, modular, kit, walls, seams, box mapping, polygon shops]
what: "The procedural town's walls showed a seam at every placed piece: each kit wall (2.5 m wide, 3 m high) maps its tiling brick or plaster on its own, so the pattern restarts at every joint and storey."
why: "Kees 2026-11-15: the generated buildings look good but you can see the seams between placed walls; a building should read as one surface."
how: "At load (ModelLoadOptions::edit), give the tiling surfaces (any material not on the pack's atlas) new UVs from their position in the piece: a box mapping by each vertex normal (faces use x and y, ends z and y, tops x and z), measured from the placed size (after the kit fit's stretch). Take the image's scale from the file's own UVs (median metres per UV unit over the triangle edges) and round it so a whole number of repeats fits the module along (2.5 m) and the storey up (3 m). Pieces on the grid then start where their neighbour ends. Leave atlas-mapped parts alone."
purpose: "Any modular kit placed on a grid by code (buildings, dungeons, WFC tiles): make the tile repeat divide the module, and map tiling surfaces by position, so neighbours line up."
kees: "my only gripe with it is that you can see seems between placed walls, i know waavefunction and other algorithms can make them seem naturally streched or belonging togehter i understand this is possible with texturees"
source: "Kees 2026-11-15 01:41; box/triplanar mapping (GPU Gems 3 ch. 1)"
settings:
  - name: KKE_TOWN_SEAMLESS
    default: 1
    range: 0 or 1
    does: 0 keeps the files' own UVs (a seam at every joint), for before and after shots
  - name: buildings log line
    default: "buildings: N tiling surfaces mapped to run on over the joints (seamless on)"
    does: how many surfaces were mapped again
proof: [showcase/3d-gameplay/task156f/]
related: [assets/synty-material-names-pick-their-texture, world/buildings-from-a-grammar-on-the-kit-grid]
---

Code: demos/crowd_demo/src/KitUv.h (continuousUvs), used in CrowdDemoTown.cpp kitModel. Test:
tests/test_town_rules.cpp `KitUv.WallPatternRunsOverTheJoints` (a 2.4 m piece fit to 2.5 m, 0.7 m
repeat becomes 0.625 m: its right edge and top end on whole repeats; the atlas part is untouched).

## Soucouyant result (2026-11-15)

Merged with 156f on soucouyant (PC batch 14, at a3ef56c7). Kees's look at the joins is still to come.
