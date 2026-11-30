---
id: world/districts-read-from-above-and-house-people
title: Give each district its own paints, and put flats on the office towers
area: world
kind: fix
status: merged
date: 2026-11-15
tasks: [156j]
tags: [districts, procedural city, offices, households, colour, mixed use, town life]
what: "PC batch 22 (156i): the overview with and without the district kits looked the same (the kits differ in detail, not at a distance), and the office row housed nobody: 942 households against 1262."
why: "A district has to read from the air as one place, or it isn't a district to the player; and a town centre where nobody lives in the tallest row empties its streets at night."
how: "TownDresser paints each district from its own palette (offices: pale stone, steel and white; shopping: cream, warm white and terracotta; the centre keeps the old six), so the colour carries where the kit's detail doesn't. ShopRules::flatsOnTop / flatsOnTopFrom (town_rules.json office_district.flats_on_top 2, flats_on_top_from 5): a tower of 5+ storeys has flats on its top two (KitUnit::flatsFrom), planned as flats off the same landing and lift, and counted as households; its desks count only the office floors."
purpose: "Any generated city: make each district differ in what reads at a distance (colour, height, roof line), and mix uses so every district has people in it at every hour."
source: "PC batch 22 report (2026-11-15 09:13): overview-after.mp4 against overview-before.mp4; the life test's households"
settings:
  - name: office_district.flats_on_top (town_rules.json)
    default: 2
    range: "0 (offices only) - 3"
    does: how many top storeys of a tall office building are flats
  - name: office_district.flats_on_top_from (town_rules.json)
    default: 5
    range: "3 - 8 storeys"
    does: from how many storeys a tower gets flats on top
  - name: KHY_TOWN_DISTRICT_KITS
    default: 1
    range: 0 or 1
    does: "0: every district in the centre's kit and paints"
proof: [tests/test_town_156j.cpp, showcase/3d-gameplay/task156j/]
related: [world/buildings-need-circulation, world/a-living-town-is-a-schedule]
---

## What happened

The two overview videos of the 156i run were the same town to the eye, and the default town's
households fell from 1262 to 942 once the office row became offices only.

## The fix

demos/crowd_demo/src/TownDresser.cpp (`kOfficeTints`, `kMallTints` in `piece`), TownRules.h/.cpp
(`flatsOnTop`, `flatsOnTopFrom`), TownLayout.cpp (sets `KitUnit::flatsFrom`, counts the homes),
TownGrammar.cpp (a storey from `flatsFrom` up gets the flat programme).

## How to check it

`Town156j.OfficeTowersHaveFlatsOnTop`: more than 60 more households with the flats, no plan or
circulation problem, still offices under them. On the PC the before/after overview pair differs at a
glance.

## Lesson

Districts must differ in what reads at a distance, and every district needs people living in it.

## Soucouyant result (2026-11-15)

Merged at 3c435809 (0 warnings, 3114 pass); Kees: passable for now. The overview before/after barely differ yet (task 156k). Proof /media/development/Software/khymera-engine/showcase/3d-gameplay/task156j/.
