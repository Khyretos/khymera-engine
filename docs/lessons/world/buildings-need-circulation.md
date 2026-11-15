---
id: world/buildings-need-circulation
title: "Generated buildings need circulation: hallways, stairs or lifts to every floor"
area: world
kind: direction
status: open
date: 2026-11-15
tasks: [156i, 156]
tags: [procedural, buildings, floor-plans, circulation, stairs, elevator, hallway, districts]
what: "The generated buildings had boxes of rooms but no hallways, stairs or elevators, so upper floors could not be reached."
why: "A building that cannot be walked through reads as fake at once; circulation is what makes a floor plan logical."
how: "Lay the circulation first: a corridor spine per floor and a stair or elevator core through all floors, then grow rooms off it. The rule checker rejects a building where any room or floor cannot be reached from the entrance. Mix every city pack (City, Town, mall, office, Shops) by district."
purpose: "Any generated building with interiors: check reachability of every room and floor before showing it."
kees: "if you want to reach the last floor, you should be able to reach that, whether it's by stairs or by elevator. So these things need to be taken into account."
source: "Kees 2026-11-15 04:36 UTC; Merrell 2010 residential layouts"
related: [world/rules-per-kind-of-generation, world/floor-plans-grown-on-the-kit-grid]
---

## Lesson

Corridors and stairs first, rooms after; every floor reachable or the building is rejected.
