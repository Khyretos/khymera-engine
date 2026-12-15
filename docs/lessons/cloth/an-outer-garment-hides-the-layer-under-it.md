---
id: cloth/an-outer-garment-hides-the-layer-under-it
title: "An outer garment hides the triangles of the layer under it"
area: cloth
kind: technique
status: queued
date: 2026-12-15
tasks: [G729]
tags: [garment, layers, poke-through]
what: "Under-layer triangles that an outer garment covers were still drawn, so skin or a shirt poked through a jacket as they moved; the art tool hid them outside the engine."
why: "Two simulated or skinned layers a few millimetres apart cross each other when they bend; what can't be seen anyway is the easiest part to stop poking through."
how: "coveredTriangles(under, outer, reach): a BVH over the outer garment; an under triangle is hidden when rays out along its front from its three corners (pulled 10% in) and its middle all meet the outer garment within reach (5 cm). withoutTriangles() drops them from the drawn indices. Test Garment.AnOuterGarmentHidesTheLayerUnderIt. [theory: not built]"
proof: [engine/src/Garment.cpp, tests/test_garment.cpp]
source: "art thread UBC outfit test 13 Dec"
related: []
---

## How to check it

Dress the UBC male in shorts and a shirt over them, hide what the shirt covers: no shorts or skin shows through the shirt as he walks.

## Lesson

Hide what is covered instead of fighting to keep it under: what isn't drawn can't poke through.
