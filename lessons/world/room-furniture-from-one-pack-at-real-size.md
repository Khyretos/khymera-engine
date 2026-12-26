---
id: world/room-furniture-from-one-pack-at-real-size
title: Take a room's furniture from one named pack, and fit each model to its real footprint
area: world
kind: fix
status: merged
date: 2026-11-15
tasks: [156g]
tags: [furniture, interiors, synty, polygon town, scale, rules, procedural city, sizes]
what: "14 town furniture models were over 12 cm off their rule (a rug 5.86 m long, a laundry bin 1 m wide). Six were another pack's model of the same name: by bare name the first pack wins, so the rugs and stool were POLYGON Dungeon's, the drawers Heist's. The rest were POLYGON Town's own, some bigger than real."
why: "Mixed packs break the room's style, and wrong sizes put a rug through the walls or a basket the size of a bed; furniture must read at the size a person knows."
how: "InteriorRules::pack (POLYGON_Town): every room's and garden's piece is looked for in that pack first (TownPiece::preferPack, CrowdDemoModule's spawn). InteriorRules::models (ModelFit: model, turn, scale) scales a model that is bigger than the real thing to its footprint (bath mat 0.6, heater 0.72, laundry bin 0.45, pet bowl 0.66) or turns one whose front is its side. Measured Town sizes became the rules' footprints (wardrobe 1.24 x 0.57, dresser 0.87 x 0.58, tall speaker 0.20 x 0.15, small pot plant 0.30 x 0.33)."
purpose: "Any generator that places assets by name: say which pack, measure each model once, and keep a per-model fit (scale, turn) in the rules instead of trusting the model's own size."
source: "PC batch 14 report (2026-11-15): the demo's 'furniture size:' lines; the pack list living-town-synty-fbx-list.tsv"
settings:
  - name: interiors.pack (town_rules.json)
    default: POLYGON_Town
    does: the pack the rooms' and gardens' models come from first; others only when it lacks one
  - name: interiors.models (town_rules.json)
    default: "4 fits (bath mat, heater, laundry bin, pet bowl)"
    range: "turn in degrees (90 or -90 for a model facing sideways), scale > 0"
    does: puts a model at its real size or facing; the size check compares the fitted size
  - name: furniture sizes log line
    default: "furniture sizes: N models checked against their rules, M off by more than 12 cm"
    does: M should be 0; each off one prints its file, size and height
proof: [showcase/3d-gameplay/task156g/]
related: [world/buildings-from-a-grammar-on-the-kit-grid]
---

The rules (demos/crowd_demo/src/TownRules.cpp, written out as demos/crowd_demo/rules/town_rules.json)
hold every footprint as width along the wall x depth into the room, in metres. A model's own size is
checked once at spawn (CrowdDemoModule.cpp, "furniture size:"), after its fit; the warning now names
the model's file so a wrong pack shows at once. The rugs, stool, drawers, counter and big pot plant keep
their estimated footprints until the PC measures POLYGON Town's own copies; a size still off then goes
into `interiors.models` (or the footprint), never a guess. Test: tests/test_town_rules.cpp
`TownRules.RoomThingsTakeTheirPackAndRealSize`.

## Soucouyant result (2026-11-15)

Merged with 156g (PC batch 17, HEAD 3e7b40c5, 3002 pass). Still open (156i): rug_01 is 2.13 x 1.76 m and rug_02 2.36 x 1.54 m against the 1.80 x 1.20 m rule; drawers fit only when turned, and their front does not face +z.
