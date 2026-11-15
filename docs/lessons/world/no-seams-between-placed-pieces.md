---
id: world/no-seams-between-placed-pieces
title: "Placed kit pieces read as one surface, with no visible seams"
area: world
kind: direction
status: merged
date: 2026-11-15
tasks: [156, 162]
tags: [procedural, wfc, seams, uv, trim, kit, walls]
what: "In the generated town the joins between placed wall pieces showed as seams."
why: "A wall built from pieces must look like one wall; visible seams give away the generator and break the natural look Kees wants."
how: "Map textures in world space (or with UVs shared across pieces) so the pattern carries on across a join, place trim and corner pieces where pieces meet, and let WFC edge matching pick neighbours whose edges agree in shape and material."
purpose: "Any generated building or cavern made of kit pieces: look at the joins close up before calling it done."
kees: "wave function colapse is looking good, and procedural generation, my only gripe with it is that you can see seems between placed walls, i know waavefunction and other algorithms can make them seem naturally streched or belonging togehter i understand this is possible with texturees"
source: Kees 2026-11-15 01:41 UTC
related: [world/rules-per-kind-of-generation]
---

## Lesson

A generated wall is one wall: the texture runs on across joins, corners get
trim, and neighbours are chosen so their edges match.

## Soucouyant result (2026-11-15)

The seamless walls merged with 156f on soucouyant (PC batch 14, at a3ef56c7). Kees's look at the joins is still to come.
