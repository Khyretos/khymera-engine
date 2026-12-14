---
id: lighting/mist-takes-lamp-light-where-it-is
title: "Ground mist takes the lamps' light where it is, so it hides the far room"
area: lighting
kind: fix
status: queued
date: 2026-12-14
tasks: ["178"]
tags: [mist, lamps, torches, dungeon, mood, scattering]
what: "In the dungeon the mist made the light seem to reach farther: the room looked less mysterious with mist than without. It was thin, and each pixel's mist was lit by the lamps as seen from the middle of its ray."
why: "groundMistAlong read the lamps once, at the middle of the ray's stretch through the mist. Mist in front of a far dark wall took a torch's light from metres away, so the dark far room was lifted. A thin layer (0.35/m) hid almost nothing."
how: "Per step (GroundMistSettings lampsAlong, mistShape.w = lampGlow): each step is lit by the lamps where it is, so a flame glows in a tight inverse-square halo. Dungeon: density 1.4, thickness 0.55, lampGlow 0.8, corridors 0.35 m. MIST=old shows the look before."
purpose: "Mist in a dark place adds mystery: it swallows what is far and glows only round the lights."
---
Kees 14 Dec 11:03 NL. Same-build proof: three runs, MIST=0 / MIST=old / default (proof-queue-1214-additions-editor.txt 11:30Z). Lua: mist.set{lampsAlong, lampGlow}.
