---
id: lighting/floods-and-room-lights-fade-too
title: "CB floodlights and room lights fade with distance, so each lamp has its own pool"
area: lighting
kind: fix
status: queued
date: 2026-12-14
tasks: [G593]
tags: [point lights, inverse square, falloff, night, moon, proof]
what: "CB at 21:00: the street was evenly white, and from above one hard-edged lit patch hid the lamp pools. Only the street lamps faded with distance; floodlights and 144 room lights still lit flat disks."
why: "The engine's plain falloff lights its whole range evenly and stops hard. Floodlight disks 24 m wide and room disks leaking through walls added up to one patch, which the night exposure then lifted to white."
how: "daynight.lua FLOOD_FALLOFF 1 (130, 30 m) and MOON_LIGHT 0.25 as tunables; town.lua ROOM_FALLOFF 1 (18). KHY_OPTION_G593=before keeps the old values. The lamps run also picks a clear spot in house 1."
purpose: "Every lamp in a game fades with inverse square, so night shows pools of light and dark between them."
---
Brightness kept: flood 130 x 0.3 / (1 + 6^2) = about 1.05 under a 6 m mast; room 18 / (1 + 2.4^2) = 2.7 on the floor against 2.6 before, a fifth of that on the street 6 m off. Moon lowered on a theory (CB thread): the exposure lifts it with the lamps. Proof: proof-recipes-1213/cb.md G593 round1212lamps at HOUR=21, before vs after with KHY_OPTION_G593=before on the same build. Follows lighting/lamps-fade-with-distance.
