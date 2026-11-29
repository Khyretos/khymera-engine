---
id: world/rules-per-kind-and-checks-that-reject
title: Own rules per kind of generation as data, hard checks that reject bad results
area: world
kind: technique
status: merged
date: 2026-11-15
tasks: [156e]
tags: [city, procedural, rules, validation, floor plan, stairs, roofs, furniture, data, json, seeds, tests]
what: "The procedural town set a stair in front of a wall, showed stores without a roof (the plans camera left the walls off) and furniture half through walls. Every number of the city, shops, flats, houses and interiors was a literal inside the generators, and nothing checked the result."
why: "Kees 2026-11-15, \"placement should be more refined and have a rule set per type of generation, so city has its rules, apartments, buildings, houses, interior they all have their own set of rules even though they use the same base algorithm\". Rules you can see and change make the look tunable without code; checks that reject make a bad seed impossible to ship."
how: "Split what each kind may be from what every result must be. (1) TownRules.h: one struct per kind (CityRules, ShopRules, ApartmentRules, HouseRules, InteriorRules with each room kind's furniture list), all on the same base algorithms (kit grid, grammar, grown plans), read from JSON (demos/crowd_demo/rules/town_rules.json; KHY_TOWN_RULES=<file>), a missing key keeps the default and an unknown one is an error that names it. The generators take the rules as arguments and draw from the random numbers in the same order, so the default town is the same one. (2) TownValidate.h: hard checks that name what they found: the shell (every built cell has its floor but a stair's hole, every top cell its roof, every outside edge a wall, no window beside a flight), the plan (every cell in one room, every room reached, walls only between two rooms, the stair's open side truly open onto a room, no doorway beside a flight), the furniture (inside its room, out of every doorway's and the stair's way, no overlap, tall pieces only against blank walls, nothing in a stair). (3) The town runs them while it is made: a plan that fails is drawn again from the same seed's next numbers, a piece of furniture that fails is left out, and the counts go to the log. (4) Tests run them over many seeds and also break a good result on purpose to prove each check fires."
purpose: "Any procedural content (towns, dungeons, interiors, WFC levels): put the per-kind numbers in data, keep the hard rules separate and run them at generation and in tests over many seeds; log what was rejected so a look check knows where to look."
kees: "placement should be more refined and have a rulesset per type of generation, so city has its rules, apartments, buildings, houses, interior they all have their own set of rules even though they use the same base algorithm"
source: "Kees 2026-11-15 00:26; soucouyant's notes on the 156c stills (showcase/3d-gameplay/task156e/before/notes.md)"
settings:
  - name: KHY_TOWN_RULES
    default: "(built in: the same as demos/crowd_demo/rules/town_rules.json)"
    range: path to a JSON file
    does: loads each kind's rules from that file; a bad file logs its error and keeps the defaults
  - name: KHY_TOWN_INTERIOR_FAR
    default: 70
    range: metres, 0 = never
    does: the floor plans' inside walls, stairs and furniture are left out past this distance from the camera (they cost the GPU 0.6 to 0.9 ms on soucouyant)
  - name: town checks log line
    default: "town checks: N buildings, 0 shell problems, 0 plan problems, R plans drawn again, F pieces of furniture left out"
    does: what the checks found while the town was made; the first problems follow as "town check:" lines
proof: [showcase/3d-gameplay/task156e/]
related: [world/floor-plans-grown-on-the-kit-grid, world/buildings-from-a-grammar-on-the-kit-grid, assets/synty-material-names-pick-their-texture]
---

## Tests

tests/test_town_rules.cpp: the shipped JSON equals the built-in rules (KHY_WRITE_TOWN_RULES=1 writes
it again), a round trip and a misspelt key; a rule changes the town (shops capped at 2 storeys);
24 whole towns (936 buildings) with zero shell and plan problems and no furniture left out; 200
seeds of suburb houses, shell, plans and furniture, each checked on its own; and the bad cases: a
floor or roof taken away, a window by the stair, the stair's open side walled, a bed pushed through
a wall or on another piece, each caught.

## What the checks did not find

The plan-level furniture checks pass, so pieces seen "half outside the floor" on soucouyant are the
model's own size or its front not being +z. The demo now compares each furniture model's footprint
with its rule once ("furniture size:" warnings) so the PC run says which.

## Soucouyant result (2026-11-15)

Merged with 156e on soucouyant (PC batch 14, at a3ef56c7). Office glass panels still need work (sent to the 156 thread).
