---
id: physics/hits-add-up-on-femfx-breakables
title: Hits add up on FEMFX breakables, so several rounds break a plank
area: physics
kind: fix
status: merged
date: 2026-11-15
tasks: [188b]
tags: [bullets, wear, damage, femfx, breakable, fracture, plank, stone, accumulate]
what: "One rifle round pushed the FEMFX plank and stone walls on the range but never broke them, and neither did the tenth: FEMFX only breaks a border while its stress is over the threshold, and keeps no memory of earlier hits. Jolt breakables already wore (khy::PieceWear)."
why: "Task 188 left it open: several rifle rounds should break a plank or a stone wall."
how: "khy::BreakGraph keeps a wear share (0..1) per border tet. report() compares the stress with threshold x (1 - wear), so a worn spot gives to a smaller load; at full wear its borders break with no stress at all. IPhysicsWorld::physicsWear(body, point, energy, radius) adds energy / Material::wearEnergy to every border tet of the piece the hit landed in (the piece of the tet nearest the spot), and a part worn through splits even if it sleeps. A first try wore tets by distance from the spot: five rounds a few cm apart each wore a different tet and nothing broke; the piece is the right unit, like khy::PieceWear on Jolt. khy_demo's guns call it with each round's energy when it stops in FEMFX."
purpose: "Anything that hits a FEMFX breakable again and again (bullets, a pick, a hammer) calls physicsWear with the hit's energy; tune how many hits it takes with Material::wearEnergy, not by lowering the fracture threshold (that makes it break under its own weight)."
kees: "one rifle round does not break the FEMFX plank or stone walls (188 hand-off; list item 188b)"
source: 188 hand-off, 2026-11-15 08:34
settings:
  - name: Material::wearEnergy
    does: "J one piece takes before it comes loose. 0 = fractureStressThreshold x 0.1 m^3. Range plank 6500 J (the 2nd rifle round into one piece, ~11 pistol rounds), stone walls 16000 J (the 4th or 5th: once worn, the round's own stress finishes it). A rifle round carries ~3.4 kJ, a pistol round ~0.6 kJ."
  - name: khy_demo panel Guns > Bullet wear
    does: "x the energy a round leaves as wear; 1 default, 0 = every round on its own (the old way)"
proof: [tests/test_break_graph.cpp, "KHY_DEMO_GUNS=1 log: plank 5 pieces after its 2nd round, near stone wall 2 pieces after its 4th"]
related: [physics/bullets-hit-push-and-stick]
---

## Details

Wear lowers the threshold rather than adding fake stress, so a worn plank
under a load (someone standing on it) can snap before it is worn through,
and an unloaded one still breaks on the last hit. Arming again (settle,
then arm) keeps the wear. Only border tets wear: a piece's inside has no
border to break.

## Cost

One float per tet. physicsWear loops over the hit part's tets once
(centres from FEMFX's current positions); nothing runs per frame.

## Soucouyant result (2026-11-15)

Merged in PC batch 26 at 3afe9aa5 (3075 pass, 0 warnings, 60 fps steady): the FEMFX plank and stone walls keep bullet wear, so a few rounds break them. Video /media/development/Software/khymera-engine/showcase/3d-gameplay/task166c/range-wear-closeup.mp4.
