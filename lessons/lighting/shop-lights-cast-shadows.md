---
id: lighting/shop-lights-cast-shadows
title: Lit shops should cast shadows; some shop lights are wrong
area: lighting
kind: fix
status: merged
date: 2026-11-14
tasks: [133i]
tags: [point light shadows, shops, night, stress test, town]
what: The lit shops cast no shadows, and some shop lighting is wrong. Kees left it to us to decide whether point-light shadows for the shop lights are affordable, using the town as a stress test.
why: Lit windows without shadows look flat; Kees called these small things that still look like bugs.
how: "Not fixed yet (task 133i): measure point-light shadow cost in the town, turn them on where they pay off, find which shops are lit wrong and why."
purpose: When a game has many lit rooms, decide shadows per light by cost and what the player sees.
kees: there's no shadows when the shops are lighted up ... I don't know how much it costs ... maybe that was a good stress test, so I will leave that up to you
source: Kees 2026-11-14 18:25
related: [lighting/count-lights-per-pixel, world/citizens-never-overlap]
---

## Notes for 133i

Idea from 133e: clip flat and shop lights to their room boxes so they stop leaking through walls onto the
facades. Today only the nearest street lamps get point shadows (key slots 15 down).

## Soucouyant result (2026-11-14)

Merged at 77d06c67: the shop lights cast shadows and room lights stay inside
their rooms, for +0.23 ms of GPU. The floor shadows inside the shops are
very black and hard; how soft they should be is a question for Kees (the
lamp look). The night street was already over budget before this (p95
19.4 ms, GPU 13.8 ms): task 148c.
