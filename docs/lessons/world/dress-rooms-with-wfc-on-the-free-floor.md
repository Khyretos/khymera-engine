---
id: world/dress-rooms-with-wfc-on-the-free-floor
title: Dress rooms and gardens with WFC on the floor the furniture left free
area: world
kind: technique
status: merged
date: 2026-11-15
tasks: [156d]
tags: [city, interiors, clutter, decoration, wfc, wave function collapse, gardens, procedural, synty]
what: "The town's rooms had their furniture and nothing else, and the gardens were bare lawn: tidy, but nobody lived there."
why: "Kees 2026-11-15: for the city demo, a functional city with proper interior and decoration that feels natural; WFC as a core feature for this kind of placement."
how: "Furniture first (rule-based, against walls). Then a grid over what is still free (0.5 m in rooms, 1 m in gardens): not furniture, not the room in front of it, not a doorway's way through or the stair. Mark each cell along a wall or in a corner. Tiles: empty, blocked, one per thing; a thing allowed only beside empty or blocked (so never two touching, the room keeps its paths), restricted to the cells its spot allows (corner, wall, floor), count limits per thing and per room, an empty cell's weight for how full. Solve with the engine's WFC (khy/Wfc.h), seeded from the town's seed. Move wall things off the wall by its half thickness. Then things on furniture tops (stacked on the piece's own height) and pictures on blank inside walls. Run every result through the furniture checks; leave out what fails."
purpose: "Any procedural interior or yard: place the big pieces by rules, then let WFC scatter the small ones on the leftover floor with adjacency, spot and count constraints; it reads natural and never blocks a way."
kees: "for our current city demo i just want to showcase making a functional city with proper interior and decoration, and also making it feel natural"
source: "Kees 2026-11-15 01:41; Gumin's WaveFunctionCollapse, Stalberg EPC 2018 (Bad North); the engine's WFC module (task 162)"
settings:
  - name: KHY_TOWN_DRESS
    default: 1
    range: 0 or 1
    does: 0 leaves the rooms with their furniture only (for before/after)
  - name: empty_weight
    default: 10 (rooms), 10 (gardens)
    does: an empty cell's weight against each thing's (town_rules.json); more is sparser
  - name: town dressing log line
    default: "town dressing: N small things in rooms (WFC), N on furniture, N pictures, N garden things; 0 rooms the solver gave up on"
    does: what was placed
proof: [showcase/3d-gameplay/task156d/]
related: [world/wfc-builds-from-kit-pieces, world/rules-per-kind-and-checks-that-reject, world/floor-plans-grown-on-the-kit-grid]
---

Code: demos/crowd_demo/src/RoomClutter.h (wfcScatter, roomScatterGrid, clutterRoom), TownLayout.cpp
(placePlans: placeTops, hangArt; dressGarden), rules in TownRules.h (ClutterRule, TopRule,
RoomRule::centre/art, GardenRules). Tests: tests/test_town_rules.cpp `RoomClutter.*` (spots,
no two touching, counts, same seed same result; a dressed town: 86 small things, 1267 on tops, 149
pictures, 80 garden things, none left out, the solver never gave up; dressing off leaves the
buildings and furniture the same).

## Soucouyant result (2026-11-15)

Merged with 156d on soucouyant (PC batch 14, at a3ef56c7). Kees's look is still to come.
