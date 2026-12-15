---
id: cloth/a-garment-nothing-holds-up-keeps-its-waistband
title: "A garment nothing holds up keeps its waistband in the gravity settle"
area: cloth
kind: fix
status: queued
date: 2026-12-15
tasks: [G714]
tags: [garment, sewing, shorts, settle]
what: "Unskinned shorts fell during sewGarment's gravity settle: a shirt hangs on the shoulders, but nothing under the hips held the shorts up."
why: "The settle turns gravity on before the garment is skinned, so a lower garment has no support."
how: "sewGarment settles once; if the top band (vertices within holdTopBand of the highest, the waistband) drops more than 2 cm on average, it settles again with that band pinned where it was sewn (SewOptions::holdIfFalls, default on; heldTop reports it). garmentTopBand() finds the band. Test Garment.AGarmentNothingHoldsUpKeepsItsWaistbandInTheSettle. [theory: not built]"
purpose: "Each garment is held where it would be worn while it settles, so it settles in place."
proof: [engine/src/Garment.cpp, tests/test_garment.cpp]
source: "art thread UBC male outfit test 13 Dec"
related: []
---

## How to check it

Sew shorts for the UBC male with a settle: the waistband stays at the hips and the legs hang from it.

## Lesson

A settle with gravity needs something to hang on; give a garment its waistband before turning gravity on.
