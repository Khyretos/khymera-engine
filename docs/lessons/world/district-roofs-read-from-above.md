---
id: world/district-roofs-read-from-above
title: From above a town is its roofs, so each district gets its own roof colour
area: world
kind: fix
status: merged
date: 2026-11-16
tasks: [156k]
tags: [districts, roofs, procedural city, overview, colour]
what: "PC run 2026-11-15 21:20 (156j): the overview with and without the district kits (KKE_TOWN_DISTRICT_KITS=0) still barely differed."
why: "156j gave each district its own wall paints, but a fly-over sees roofs: every flat roof was the same grey slab, so the districts only showed from the street."
how: "TownDresser::piece tints a district building's flat roof slab: the office row slate blue (0.66, 0.82, 1.10), the shopping streets terracotta (1.10, 0.68, 0.48), both under 1.1 so nothing glows; the centre and KKE_TOWN_DISTRICT_KITS=0 keep the grey. The parapet keeps its pack's look."
purpose: "Any generated city or map with zones: make a zone read from the camera that will see it; for a top view, colour the roofs."
source: "156j PC overview-before.mp4 and overview-after.mp4 (showcase/3d-gameplay/task156j/)"
settings:
  - name: KKE_TOWN_DISTRICT_KITS
    default: "1"
    range: "0 or 1"
    does: "0 draws every building in the centre's kit and grey roofs (the before)"
proof: [showcase/3d-gameplay/task156k/]
related: [world/districts-read-from-above-and-house-people]
---

## What happened

The two overview videos, with and without the districts, looked alike from the air.

## The fix

`demos/crowd_demo/src/TownDresser.cpp` `piece`: the roof tint by facade kit.

## How to check it

overview-after.png against overview-before.png (TEST-156k.md): the office row's roofs blue-grey and
the shopping streets' terracotta in the after, all grey in the before.

## Lesson

Check a look from the camera that will judge it.
