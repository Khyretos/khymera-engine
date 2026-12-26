---
id: destruction/street-holds-60-fps
title: Jackhammer street holds 60 fps with many loose pieces
area: destruction
kind: fix
status: merged
date: 2026-11-14
tasks: [132c]
tags: [jackhammer, street, performance, debris, bonds, anchor, soil]
what: The jackhammer street fell to 47-56 fps (18-21 ms) once many pieces were loose, and the breaker was a grey box.
why: 60 fps is the floor; a destruction scene that drops below it fails the budget.
how: "The cause was one blow on the soil (the single anchored piece) cutting the bonds of the whole road: 113 held pieces fell as one body. Soil toughness 0, no lift-out of anchor chunks; loose bits go kinematic when still; a push cap on loose bits; debris limit; only dirty mesh lists are sent."
purpose: Never let one tool hit cut an anchor; profile by the worst frame, not the average.
source: 132b PC run 2026-11-14 01:29; merged at 91bc9ebf
settings:
  - name: RigidBreakables restAfter / thaw / removeBelow
    does: loose bits go kinematic 'still' and wake on a hit
  - name: chisel push cap
    default: 3 m/s
    does: the most the breaker pushes a loose bit
  - name: street maxDebris
    default: 200
    does: loose pieces kept
  - name: stressIterations
    default: 16
    does: weight solver iterations in the street
proof: [showcase/physics/task132c/]
related: [destruction/rubble-goes-quiet, destruction/feels-detailed-not-is-detailed]
---

## Numbers

Cloud demo frame 9.5 -> 1.36 ms. Also: RigidWorld::takeContacts now sorts contacts, so 0 threads and 3
threads give the same result (that fixed the flaky TheRubbleGoesQuietWhicheverWayItFalls).

## Lesson (tested)

The street did not slow down because there were "many loose pieces". It slowed down because one blow on the
soil cut the bonds that held the whole road. A profile with averages hid it; the worst frame showed it.

Open (132e): both hands sit wrong on the Synty jackhammer handles.
