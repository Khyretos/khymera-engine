---
id: world/interiors-inside-their-rooms
title: Interiors and counters stand inside their buildings
area: world
kind: fix
status: merged
date: 2026-11-13
tasks: [133]
tags: [town, interiors, shops, synty, modular, prefab]
what: Shop interiors and counters stood outside the buildings, and some prefab buildings had no windows or floors and looked wrong from afar.
why: Characters serving at a counter in the street is the kind of bug that ruins a city.
how: The town is rebuilt from Synty POLYGON Shops modular walls, floors, windows and roofs; every interior is placed inside its room and a test checks every spot with its spread against the room's walls.
purpose: Build anything with an inside from pieces that make the room; never drop a room into a prefab.
kees: The interiors are literally outside ... you see the characters outside with a counter. They're not inside of a shop
source: Kees 2026-11-13 12:35; lit interiors OK'd 16:56
proof: [showcase/3d-gameplay/task133/]
related: [world/city-feels-lived-in]
---

## Lesson (tested)

A room put into a prefab building is a guess, and a guess drifts outside the walls. Build what has an
inside from pieces that make the room, and test the inside against the room's walls:
`TownKit.ShopAndFlatInteriorsFitTheirRooms` checks every spot with its spread (where people actually stand
round it). The old layout fails it at once (the staff spot 2.5 m behind the counter, spread 0.8 m, reaches
0.9 m past the back wall).

Cost: the kit adds +1.5 to 2.3 ms GPU in the day; merging each block's pieces into one model is the next
step if needed.
