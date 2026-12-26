---
id: destruction/no-piece-under-a-tenth-of-a-kilo-and-none-left-hanging
title: "No piece lighter than 0.1 kg, and a removed body wakes what lay on it"
area: destruction
kind: fix
status: queued
date: 2026-12-05
tasks: [rule]
tags: [destruction, breakables, mass, sleep, hanging, pieces, jolt, kontact]
purpose: "Every breakable in every game: what breaks off falls and lands, and every piece weighs something you can read."
what: "Kees, 3 Dec (KD): small pieces stay hanging in the air; there are 0 kg pieces (0.1 kg should be the least, masses to 2 decimals)."
why: "Jolt does not wake bodies that rested on a body when that body is removed: a sleeping piece stayed asleep where its support had been (a piece split away, a delivered or vacuumed piece taken out). A crumb's mass came from its volume alone (a few grams), read 0.00 kg and flew like dust."
how: "RigidWorld::remove (one body or many) wakes the slab over each removed body's top after it is gone; what is still held falls asleep again. A split and a debris-budget trim use removeWithoutWaking (no wake). RigidBreakables::Options::minPieceMass (0.1 kg) is the least a loose piece weighs; heavier pieces of one material keep the physics' own mass (setting every mass from the pieces' volumes shifted scenes four tests hold), mixed ones are set to 2 decimals. Show masses to 2 decimals in the UI."
---
Test: tests/test_crowd_shapes.cpp RemovingABodyWakesWhatLayOnIt (a box asleep on a box falls once the lower box is
removed). [theory] until a PC run shows a KD house coming down with no piece left in the air.

Nails (the same note): a fastener already lets go (fastener.get(id).holding false, hook FastenerLetGo) when the piece
it holds or the piece it is driven into is gone; KD hides its pull-out prompt on that.
