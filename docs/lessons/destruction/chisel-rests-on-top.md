---
id: destruction/chisel-rests-on-top
title: "A tool's foot rests on the highest thing under all of it, not under one ray"
area: destruction
kind: fix
status: merged
date: 2026-11-15
tasks: [189]
tags: [jackhammer, breaker, chisel, clipping, raycast, ground, contact, body limits]
what: "The jackhammer's chisel went into the street instead of standing on top of it. It now rests on the highest surface under its whole foot and never sinks below it."
why: "Kees hates clipping. A tool that goes into the floor reads as weightless and fake (body rule, 2026-11-14 17:31: nothing passes through objects, stop at the surface)."
how: "Two causes. (1) The chisel's height came from ONE ray down the middle of its tip. Between the street's pieces there are cracks, and round a hole there is a rim: the middle ray fell through to whatever was below, and the rest of the foot was drawn inside the pieces beside it. Now kke_destruct::chiselRest casts the middle ray plus a ring of 6 round the foot's edge (BreakerFit::tipRadius, measured on the bit's lowest 3 cm) and takes the highest hit. (2) Rising onto a lump was eased at 2 m/s, so for about a tenth of a second the chisel stood a few cm inside the lump. Now it steps up at once; it still drops into its hole no faster than falling."
purpose: Anything that stands on the ground (a tool, a foot, a prop set down) measures the ground under its whole footprint, not under its centre. A point ray is only right for a point.
kees: "the jackhammer is through the floor, and the jackhammer should make contact on top of the floor itself. It should not go through it. So I'm guessing the bounding boxes or the hitbox is not very clear there."
source: Kees 2026-11-15 04:29 UTC (showcase review)
settings:
  - name: kChiselRing
    default: 6 rays
    range: 0 (middle ray only) and up
    does: "rays round the foot's edge, besides the middle one"
  - name: BreakerFit::tipRadius
    default: "measured (the bit's lowest 3 cm, level distance from the tip)"
    does: "how wide the ring is; logged as 'its foot N mm round the tip' on the breaker: line"
  - name: breaker ground follow
    default: up at once, down 3 m/s (9.81 m/s2)
    does: the chisel steps up onto a lump at once (never inside it) and drops into its hole no faster than falling
  - name: KKE_DESTRUCT_DEBUG
    default: 0
    range: 0 or 1
    does: "logs a 'chisel:' line every 60 frames and on every frame the drawn tip is more than 5 mm below the surface under its foot, with the count of such frames"
proof: [tests/test_demolition.cpp Demolition.TheChiselStandsOnTopOfTheFloorNotInACrack, showcase/physics/task189/]
related: [animation/hold-a-tool-by-its-grips, animation/hands-stop-at-surfaces, destruction/tools-are-obvious-and-physical]
---

## How to see it

`KKE_DESTRUCT_SCENE=4 KKE_DESTRUCT_AUTOFIRE=6 KKE_DESTRUCT_DEBUG=1`: every
`chisel:` line gives the drawn tip, the top of what is under its foot and
what the middle ray alone found. Where those last two differ, the old rule
put the foot inside the street. The line ends with how many frames the tip
was more than 5 mm in; that should stay 0.

## Soucouyant result (2026-11-15)

Merged with 189 (PC batch 21, HEAD 0156d3f1, 3042 pass): 0 of 2341 frames with the chisel more than 5 mm into the ground; the old middle ray was up to 225 mm low. Kees's look is still to come.
