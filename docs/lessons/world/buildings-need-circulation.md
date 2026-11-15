---
id: world/buildings-need-circulation
title: "Generated buildings need circulation: hallways, stairs or lifts to every floor"
area: world
kind: fix
status: merged
date: 2026-11-15
tasks: [156i, 156]
tags: [procedural, buildings, floor-plans, circulation, stairs, elevator, lift, hallway, corridor, districts, reachability]
what: "The generated buildings had boxes of rooms but no hallways, stairs or lifts to every floor: a kitchen opened only off a bedroom, a corner building had no stair at all, and its top floor could not be reached."
why: "A building that cannot be walked through reads as fake at once; circulation is what makes a floor plan logical, and a player who walks in must reach every floor."
how: "Lay what spans the floors first (Hahn et al. 2006 via Lopes et al. 2010): every lot of 2+ storeys gets a stair core, corners and 2-cell fronts too; offices and flats of 4+ storeys get a lift against the back wall beside the stair, its door onto a lobby cell that joins the landing. Then grow each floor's rooms round it (Lopes 2010), carve corridors from the hall or landing to rooms that touch none (Marson & Musse 2010), swap what two same-size rooms are when that gives each a way in, and as a last resort turn a spare bedroom or office into a corridor. Doors come from the circulation first (Merrell 2010's tree, two phases). validateCirculation rejects a building with a floor and no way up, a missing stair or lift storey, a room not reached from the street, or a room that opens only through a bedroom, kitchen or bathroom (an en-suite bath or an office's own toilet is fine). Districts mix the packs: the centre (POLYGON Shops), the shopping district by the plaza (Shopping Plaza glass), the office district (POLYGON Office walls, glass, lift doors and desks), the suburb (Town houses). Over 24 towns: 0 circulation problems, 2640 buildings of 2+ storeys, 2640 stairs, 284 lifts."
purpose: "Any generated building with interiors: place the stairs and lifts first, grow rooms round them, and test reachability of every room and floor before showing it."
settings:
  - name: apartments.elevator_from_storeys
    default: 4
    range: 2 to 8 (town_rules.json)
    does: flats this many storeys and up get a lift (on lots of 4 x 3 cells and more); offices always (2 x 3 or 3 x 2 and more)
  - name: apartments.core_on_corners
    default: "true"
    range: "true or false"
    does: corner lots get a stair core too (false leaves them without one, and the checker says so)
  - name: city.districts
    default: "true"
    range: "true or false"
    does: the shopping district by the plaza and the office district in the north row, each with its own rules and pack; false one district as before
  - name: shopping_district / office_district storeys
    default: 2-4 / 4-7
    range: as the shops rules
    does: how tall each district builds
  - name: KKE_TOWN_DISTRICT_KITS
    default: 1
    range: 0 or 1
    does: 0 draws every district in POLYGON Shops' kit (for before/after pictures)
  - name: KKE_CROWD_VIEW=inside
    default: "not on"
    range: a camera
    does: walks in at an office's door, across its lobby and up in its lift to the top floor
  - name: floor tries
    default: 32 + 32
    range: code constant (FloorPlan.cpp kTries)
    does: how often a floor is grown before keeping the best; the second 32 may turn a spare bedroom or office into a corridor
proof: [tests/test_town_circulation.cpp, showcase/3d-gameplay/task156i/]
kees: "if you want to reach the last floor, you should be able to reach that, whether it's by stairs or by elevator. So these things need to be taken into account."
source: "Kees 2026-11-15 04:36 UTC; Merrell, Schkufza & Koltun 2010; Marson & Musse 2010; Lopes et al. 2010; Parish & Müller 2001 (districts by density); github.com/Ryan-M3/housify (read, not copied)"
related: [world/rules-per-kind-of-generation, world/floor-plans-grown-on-the-kit-grid, world/city-feels-lived-in]
---

## Lesson

Stairs and lifts first, then the rooms round them, then corridors where a room touches no hall;
every room and floor reachable from the street, or the checker rejects the building.

## What went wrong on the way

- A lift in the middle of a 3 x 3 floor cut the back row off from the landing: 294 rooms had no way
  in. Against the back wall beside the stair, with a lobby cell in front, it left 0.
- A shop room recut beside the core kept its old front: on a corner it faced the side street and was
  one cell deep. The room faces the street the core is cut along.
- A corner entry cell has two street edges: only the one the stair opens to is the flats' door.

## Soucouyant result (2026-11-15)

Merged with 156i (PC batch 22, HEAD 02f518ce, 3055 pass, 60 fps): the circulation check finds 0 problems, with 113 stairs, 9 lifts and 497 halls. Leftovers in 156j: lift doors, open glass sides on the top floor, furniture sizes.
