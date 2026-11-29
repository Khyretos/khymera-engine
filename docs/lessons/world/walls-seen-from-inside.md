---
id: world/walls-seen-from-inside
title: One-sided wall pieces get their backs, so rooms are walled from inside
area: world
kind: fix
status: queued
date: 2026-11-21
tasks: [218, 218d]
tags: [walls, culling, backface, interior, town, synty, two-sided]
what: "Inside the town's buildings (the lift, the flats) the walls were not drawn: from inside you saw straight out; from just outside you saw the inside."
why: "Synty's wall pieces are one-sided sheets facing out and the model pipeline culls back faces, so seen from behind they vanish."
how: "The crowd demo gives each building piece with 'Wall' in its name its triangles again facing the other way (khy::makeTwoSided, which leaves a mesh that already has its backs alone), on the town's worker thread."
purpose: "Every room has all its walls seen from inside, in any town."
kees: "the inside walls are transparent ... from the inside the face is either culled or inverted or not visible"
source: Kees voice notes, 2026-11-21 (task 218-13)
settings: []
proof: []
related: []
---

## What happened

The lift/apartment autoplay and flying into the generated city's buildings.

## The fix

`wallsBothSides` in demos/crowd_demo/src/CrowdDemoModule.cpp. Not seen on a
screen in the cloud (no GPU): Kees must look.

## Lesson

A one-sided piece used as a room's wall needs its back drawn.
