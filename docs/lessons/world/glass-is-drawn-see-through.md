---
id: world/glass-is-drawn-see-through
title: Draw a pack's glass see-through instead of leaving it out
area: world
kind: fix
status: merged
date: 2026-11-15
tasks: [156j]
tags: [glass, windows, shop fronts, translucent, synty, procedural city, rendering]
what: "The town's kit pieces dropped their glass parts (models draw no see-through glass), so the office lobbies and the top floors' glass sides read as empty air with frames floating in it (PC batch 22, 156i); every window was an open hole."
why: "Glass tells a building is closed and lived in; a frame with nothing in it reads as a ruin or a bug."
how: "TownDresser keeps each file's glass parts ('..._Glass' parts, or a material named glass) aside per file; glassOf(piece) puts them in the town's frame with both faces. The crowd demo merges the whole town's glass into one DynamicMeshRenderer mesh, uploaded once when the town is built, and draws it in renderTranslucent (drawTranslucent, a light blue-green filter, roughness 0.05, index 1.5), not in the walls-off view."
purpose: "Any pack with glass parts: draw them with the translucent pass in one merged mesh per static scene, not as opaque models and not left out."
source: "PC batch 22 report (2026-11-15 09:13): top-floor glass and glass-close.png"
settings:
  - name: KHY_TOWN_GLASS
    default: 1
    range: 0 or 1
    does: "0 leaves the glass out (open frames, as before)"
  - name: "town glass: N triangles, see-through (log)"
    default: "N > 0 with the packs installed"
    does: how much glass the town draws (one draw call)
proof: [showcase/3d-gameplay/task156j/]
related: [world/generated-towns-dress-their-kit-in-cpp]
---

## What happened

156g-156i left the glass parts out of every wall piece, because a model's material can't be see-through.
The office district's tall glass fronts and the shopping streets' shop windows then showed the room
behind with no pane, and the upper storeys' glass sides read as open air.

## The fix

demos/crowd_demo/src/TownDresser.cpp (`kitModel`'s edit and `glassOf`) and CrowdDemoTown.cpp
(`spawnKit`, `renderTranslucent`). Both faces are added because a pane is a single quad and is seen from
the street and from inside.

## How to check it

`KHY_CROWD_VIEW=street` and `inside`: the shop windows and lobby glass show the room behind tinted, with
a sky reflection at grazing angles; `KHY_TOWN_GLASS=0` shows the open frames. Perf row with and without.

## Lesson

Never leave glass out to dodge transparency: draw it in the translucent pass, merged, after everything
opaque.

## Soucouyant result (2026-11-15)

Merged at 3c435809: glass is clear from inside, but still looks milky from outside up close, and dark frames float about 1 m outside the top-floor glass (task 156k). Proof /media/development/Software/khymera-engine/showcase/3d-gameplay/task156j/.
