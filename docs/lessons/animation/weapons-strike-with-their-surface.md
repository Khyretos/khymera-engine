---
id: animation/weapons-strike-with-their-surface
title: "Weapons strike with their surface: the edge, the face or the point leads"
area: animation
kind: fix
status: merged
date: 2026-11-15
tasks: [196]
tags: [combat, weapons, strike-surface, edge, flat]
what: "Every weapon says what strikes (edge, face or point) in its combo table; the held blade rolls about its length so that surface leads into the target, a thrust tilts at the nearest hurt box, and a hit with the wrong side (the flat) does wrongScale of the damage and poise."
why: "A sword landing flat-first with full damage looked wrong; Kees: weapons hit with their defined strike surface."
how: "Weapon::strike (Moveset.h), JSON strike {kind, from, to, sides, wrongScale, aimDegrees, thrustTilt}; strikeWideAxis finds the edges from the striking part's cross-section (2D covariance, flatness under 1.6 = round, nothing to aim); ScriptCombat aim() rolls at most 75 degrees at 900 deg/s; Combatant::setStrikeScale. Placed weapons get combat.heldAdjust for player.holdAdjust."
purpose: "Any melee weapon: set its strike surface; check info.surface and events' strikeScale."
kees: "Weapons hit with their defined strike surface (edge/plane/point)"
source: "Kees standing direction, task 196"
related: [animation/hits-land-on-the-part-and-the-balance-decides, feel/no-clipping]
---

## Lesson

The weapon's geometry decides what can hit; the swing aims that part.

A knocked-down fighter's sword stood upright on its point beside the body (202b PC run): the blade was turned out of the fighter's own lying hurt boxes, which pushed it up. Now a fighter that is down lays its weapon on the floor beside it, pointing away from the body, eased in over 0.2 s (layHeldOnFloor).

Round sticks (the torch stand-in) first counted as flat and did 4 damage: the flatness check makes them round, quality 1.

## Soucouyant result (2026-11-16)

Merged at 9ae3fd53 (0 warnings, 3165 pass), +0.10 ms. Proof: showcase/3d-gameplay/task196/ (spar-auto.mp4, spar-hammer.mp4). The hilt grip is kept. Open (196b): the swings pass over a partner that leans back, so contact is rare.
