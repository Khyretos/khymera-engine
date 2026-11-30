---
id: world/furniture-plans-take-the-models-own-size
title: Plan furniture at its model's own size, measured before the plans are drawn
area: world
kind: fix
status: merged
date: 2026-11-15
tasks: [156j]
tags: [furniture, interiors, synty, polygon office, polygon town, rugs, sizes, floor plans, procedural city]
what: "PC batch 22: eight town furniture models were off their rules by more than 12 cm (POLYGON Office's Desk_02 is a 1.96 x 1.96 m corner desk against a 1.40 x 0.70 rule, Desk_01 1.96 x 0.88, the cabinets fit only turned, the plant, water cooler, drawers and Town's Plant_02). Rug_01, fitted by one even scale, left its 1.8 x 1.2 m spot short at 1.45 x 1.20."
why: "A rule's footprint is what the floor plan makes room for: a desk bigger than its rule reaches through the wall or into the next desk, and a guessed size needs a PC run per model to correct. The real size is in the model, so the plan should read it."
how: "InteriorRules::fitMeasured (TownRules.h): before buildTown the crowd demo loads each room rule's model as it will draw it (InteriorRules::pack first) and measures its bounds; a rule whose model, after its ModelFit turn and scale, is more than 12 cm off takes the model's footprint (log: 'furniture fitted to its model:'). Flat things get ModelFit::stretch: stretched along each side to their spot when placed (TownPiece::stretchTo), as thin as they were. POLYGON Office's cabinets get the drawers' quarter turn."
purpose: "Any generator placing assets by a footprint rule: measure the installed model first and plan with its size; keep the rule's size only as the stand-in's when the pack is missing. Stretch flat things (rugs, mats, posters) to their spot instead of scaling them evenly."
source: "PC batch 22 report (2026-11-15 09:13): the 'furniture size:' lines of the 156i run"
settings:
  - name: fitMeasured tolerance
    default: 0.12 m
    range: "0.05 - 0.3 m"
    does: how far a model may be off its rule before the rule takes the model's own footprint
  - name: interiors.models[].stretch (town_rules.json)
    default: "true for SM_Prop_Rug_01, SM_Prop_Rug_02, SM_Prop_BathroomRug_01"
    range: true or false
    does: stretches the model along its width and depth to its rule's footprint exactly (for flat things)
  - name: "furniture fitted to its models: N rules took their model's own size (log)"
    default: "N > 0 on the first run with the packs, then 'furniture sizes: ... 0 off by more than 12 cm'"
    does: says which rules were corrected and to what
proof: [tests/test_town_156j.cpp]
related: [world/room-furniture-from-one-pack-at-real-size, world/floor-plans-grown-on-the-kit-grid]
---

## What happened

The 156i run on soucouyant printed eight "furniture size:" warnings: the office desks, cabinets, plant
and water cooler, POLYGON Town's drawers, Plant_02, and Rug_01, which 156i had fitted by its longer
side to 1.45 x 1.20 m, too small for the 1.8 x 1.2 m spot in front of the couch.

## The fix

`InteriorRules::fitMeasured` (demos/crowd_demo/src/TownRules.cpp) takes a function that returns a model's
own size; `CrowdDemoModule::buildTown` passes one that loads the model the town will draw (the same
pack preference as the spawn) and returns its bounds. Each rule's item, small-room item and centre
piece is checked after its ModelFit turn and scale, and a rule more than 12 cm off takes the model's
footprint, so the floor plan, the furniture checks and the "furniture size:" log all use the real size.
The rugs and the bath mat carry `stretch` in `interiors.models`: `TownLayout` records the planned
footprint as `TownPiece::stretchTo` and the spawn scales width and depth to it separately.

## How to check it

`Town156j.FurnitureRulesTakeTheirModelsOwnSize`: a corner desk measured at 1.96 x 1.96 m gives its
rule that size, a desk within 12 cm keeps its rule, the turned cabinets take their length along the
wall, the rugs keep their 1.8 x 1.2 m spot and the town still passes every plan and circulation check.
On the PC: `furniture sizes: ... 0 off by more than 12 cm` in the crowd demo's log.

## Lesson

Plan with the size of the model you will draw, measured when it loads; a rule's size is only the
stand-in's. Stretch flat things to their spot instead of scaling them evenly.

## Soucouyant result (2026-11-15)

Merged at 3c435809. Open: Town SM_Prop_Plant_02 is not fitted (0.72 x 0.71 against the 0.45 rule) and there is no Town flat furniture still yet (task 156k). Proof /media/development/Software/khymera-engine/showcase/3d-gameplay/task156j/.
