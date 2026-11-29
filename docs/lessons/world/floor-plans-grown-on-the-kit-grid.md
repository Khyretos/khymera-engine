---
id: world/floor-plans-grown-on-the-kit-grid
title: Split houses and flats into rooms by growing them on the kit's grid, doors as a tree
area: world
kind: technique
status: merged
date: 2026-11-14
tasks: [156c, 156e]
tags: [city, interiors, floor plan, rooms, procedural, constrained growth, stairs, flats, synty, seed, furniture]
what: Every storey of a house or a flat was one big room with a few pieces of furniture in it. Now each house has a hall, living room, kitchen, bedrooms and a bathroom, with inside walls, doorways and a stair behind the front door; the flats over the wider shops have their own street door, a stair core with a landing on every floor and a flat off it; every room gets furniture of its kind.
why: A city you can walk around and look into (Kees's Watch Dogs goal) needs homes that read as homes; one open box per floor reads as a placeholder, and later physical items (task 157) need real rooms to stand in.
how: "Plan on the building kit's own 2.5 m grid so every inside wall stands on a cell edge and is a real kit piece. Put the fixed rooms first (stair, hall or landing, the shop). Grow the program's rooms from seed cells (Lopes et al. 2010): the first room at the entrance, the others where their kind likes to be (living rooms to the street, kitchens and bathrooms to the back), spread apart; grow whole rows while a room stays a rectangle and under its size, then single cells (L shapes), then give leftovers to a neighbour (living room first, bathroom last). Doors: a tree over the rooms from the entrance (Prim's, best pair first) scored by Merrell et al. 2010's rules: hall and landing hand out the doors, then the living room; never a bathroom off the kitchen. Stairs: one cell per storey, a U (task 156e): up the near half away from the room it opens to, round on a half landing along the back wall, up the far half towards that room again, so one steps off the top into the room above; the edge it opens on has no wall at all (not a doorway half in front of the flight), and the last flight is railed off on the storey above. Furniture: each room kind's list, the important piece first (bed, couch, sink), against a wall facing in, inside the room, clear of every doorway and of each other; tall pieces only against blank walls (inside or party walls), never in front of windows."
purpose: "Any procedural building with interiors: plan on the asset kit's grid, keep the stair and doors as hard constraints placed first, and test the plans over many seeds (every cell in one room, every room reached, the rooms a home needs)."
kees: we can make houses and apartment buildings with the building blocks ... add it to the city demo so we build the city entirely procedurally
source: Kees 2026-11-14 20:42; papers he sent 23:05 (Müller 2006, Merrell 2010, Hendrikx 2013), research note research/procedural-buildings-156a.md
settings:
  - name: KHY_TOWN_PLANS
    default: 1
    range: 0 or 1
    does: 0 gives task 156b's one furnished room a storey (same buildings), for before/after videos
  - name: KHY_CROWD_VIEW=plans
    default: "off"
    range: view name
    does: the camera from above over each house and stair core in turn, five seconds each, the walls off
  - name: roomProgram
    default: houses hall + living + kitchen + bedrooms + bath; flats living (+ kitchen from 5 cells) + bedrooms + bath
    does: which rooms a storey gets by its size in cells (FloorPlan.cpp)
  - name: door rules
    default: hall/landing 3, living 2, bedroom 0.8, kitchen 0.4, bath dead end; bath off kitchen -3
    does: doorScore in FloorPlan.cpp, which room each door opens from
proof: [showcase/3d-gameplay/task156c/]
related: [world/buildings-from-a-grammar-on-the-kit-grid, world/interiors-inside-their-rooms, world/city-feels-lived-in, feel/no-clipping]
---

## Rules that keep it clean

- Plans are pure data from one seed; the town's lots and heights stay exactly as before (the stair
  cores and plans draw from their own generators).
- A stair core only on side lots 3+ cells along their street with 2+ storeys: the shop keeps the rest
  and its door moves off the core's cell; corners and narrow lots keep task 156b's flats.
- A stair cell has no floor over its flight and no ceiling under it; its outside walls are plain
  (no window behind a flight). Task 156e made it a U with a half landing (one straight flight rose
  51 degrees and ran into the back wall).
- Furniture that would fall outside the storey's lit room (a core hall beside a shop) is left out.

## Tests

tests/test_floor_plan.cpp: 600 houses and 1000+ flats over 150 seeds; every cell in one room, every
room reached through doorways, one door per room pair, no bathroom off a kitchen, the rooms each home
needs, furniture inside its room, out of doorways and not overlapping; the same seed gives the same
town and KHY_TOWN_PLANS=0 the old one. tests/test_town_kit.cpp: floors and ceilings account for the
stair holes; one flats' door per cored shop.

## Soucouyant result (2026-11-15)

Merged (4812b1d9, 08c0928c). Still open in task 156: some walls are partly
dark, the furniture is too big, and the interiors cost 0.6 to 0.9 ms more
GPU.
