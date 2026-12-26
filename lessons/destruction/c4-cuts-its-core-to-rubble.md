---
id: destruction/c4-cuts-its-core-to-rubble
title: "A C4 cuts its core to rubble before it throws it"
area: destruction
kind: fix
status: queued
date: 2026-11-26
tasks: [218, 225]
tags: [c4, charge, blast, rubble, fracture, feel, breakables, destruction, pin]
what: "Cloud CB film 2026-11-26 (b57, PROOF=c4throw): flash, sparks and the player knocked down, but the C4 on a brick panel (pieces 0.45 m) threw about ten big slabs that lay within a few metres. Kees's 'pieces everywhere' was not there."
why: "Kees: C4 is an explosion that throws pieces everywhere."
how: "RigidBreakables::chargeCut (0.15 m): a charge with a push within blastContact of an object first cuts the pieces of its core (chargeCore x radius) to about that size with the material's own pattern (as crackHit does), fracture on or not, then bursts them as before. Engine test on the CB wall: 22 pieces thrown over 0.6 m, furthest 13 m, without the cut; 69, furthest 21.8 m, with it, and more of the wall stands (58% vs 21%). A BreakablePin on a cut piece now goes on with the piece cut from it that holds its point (object space), not the nearest piece in the world, which was a rim piece once the cut pieces had flown."
purpose: "Every charge, grenade or rocket against a wall in any game."
kees: "C4 throws pieces everywhere"
source: "Tests ScriptBreakables.AChargeCutsItsCoreToRubbleBeforeItThrowsIt and BreakablePin.LuaPinsFollowAndUnpin."
settings:
  - name: RigidBreakables::chargeCut
    default: "0.15"
    range: "0 (throw the pieces it has) or 0.05-0.5 m"
    does: how small a charge cuts its core before throwing it; smaller is more rubble and more pieces to simulate
related: [destruction/c4-bursts-its-whole-core, destruction/sledge-face-bursts-back-at-you]
---

## Lesson

A burst is judged by how many pieces you see fly, not by how much breaks. A
wall made of big pieces throws big slabs however hard the charge is: cut the
core first. Anything that remembers a piece by its id (a pin, a decal) must
follow the cut, in the object's own space.

## Proof [proven, engine test; CB film in the thread report; PC theory]
