---
id: cloth/a-garment-carries-how-it-is-worn
title: "A garment carries its layer, ease and back depth in its own file"
area: cloth
kind: fix
status: queued
date: 2026-12-15
tasks: [G715]
tags: [garment, layers, data]
what: "Dressing the UBC male in shorts and a shirt needed the order, the back depth and the ease tuned by hand for each outfit."
why: "Those numbers lived in the art tool and in the templates' code (back panel 4 cm behind the body), not with the garment."
how: "GarmentPattern::wear {layer, ease, backDepth}, saved as \"wear\" in the pattern's JSON (older files read as a shirt). garmentWearForLayer and garmentStyleForLayer give each layer's usual values (4-5 cm more room a layer out); the templates lay their back panel at backDepth; dressingOrder() sews inner layers first. Test Garment.EachGarmentCarriesHowItIsWornAmongOthers. [theory: not built]"
purpose: "What a garment needs to be worn well travels with it, so an outfit dresses without hand tuning."
proof: [engine/src/Garment.cpp, tests/test_garment.cpp]
source: "art thread UBC male outfit test 13 Dec"
related: [cloth/an-outer-garment-hides-the-layer-under-it]
---

## How to check it

Dress the UBC male with a shirt (layer 1) over shorts (layer 1) and a jacket made with garmentStyleForLayer(2): sewn in dressingOrder, nothing tuned by hand, nothing showing through.

## Lesson

Numbers tuned per outfit are data the garment should carry.
