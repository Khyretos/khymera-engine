---
id: world/town-hand-edits-survive-regenerate
title: The town's inside walls keep hand edits when the town is made again
area: world
kind: technique
status: merged
date: 2026-11-21
tasks: [158]
tags: [city, blueprint, editor, regenerate]
what: Hand edits to a house's inside walls (a wall out, a doorway in) are laid over its floor plan every time the town of that seed is built
why: a generated world is only a starting point when the edits you make by hand survive the next generate
how: the floor plans become blueprint wall places (khy/Blueprint.h); an edits file is applied to them after the plan passes its checks
purpose: a town you tuned by hand stays tuned when you change anything else and regenerate
settings:
  - name: KHY_TOWN_EDITS
    default: data/blueprints/city-<seed>.json
    range: a file path
    does: the edits file laid over this town's inside walls
proof: []
---

## What happened

Task 158-9 gave the dungeon one building model with hand edits that survive regenerating. The crowd town's floor plans (FloorPlan.h) had no such model: a regenerate rebuilt every wall.

## The fix

demos/crowd_demo/TownBlueprint.{h,cpp}: `buildingBlueprint` writes one wall place per cell edge ("e:<storey>:<x>,<y>:<side>", the plan's own cell, so a key names one wall of one building) and `applyBlueprintEdits` lays the edits back over the plans. TownOptions::edits carries them; CrowdDemoModule loads `data/blueprints/city-<seed>.json`.

## How to check it

tests/test_town_blueprint.cpp: a wall removed from a house is gone after the same seed is planned again, a doorway put in stays, an edit for another building is ignored. Editing the city from the editor's plans comes in a later step; for now the file is written by hand or by blueprint::edit.

## Lesson

Give every generator one document its walls and items live in, and lay hand edits over it by stable keys, so regenerating never throws a hand edit away.
