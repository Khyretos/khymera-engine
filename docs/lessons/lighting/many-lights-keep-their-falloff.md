---
id: lighting/many-lights-keep-their-falloff
title: "Lights past the 14 key slots keep the inverse-square falloff a script asks for"
area: lighting
kind: fix
status: queued
date: 2026-12-14
tasks: [G593]
tags: [lights, many lights, clustered, inverse square, street lamps, night]
what: "Windows proof on 4e75014fb at 21:00: the house fronts were fixed, but the road was still one broad lit area with no pool per post (road patch 124/255, brighter than r3)."
why: "ScriptLights::add copied inverseSquare only into the 16 key slots. CB's 9 floodlights take most of those, so nearly every street lamp and room light became a many light with the plain falloff: a flat disk to its range. Every pool tuned since r1 assumed a falloff that never ran."
how: "ScriptLights::add sets inverseSquare on a many light too (the upload and the clustered shader already read it). Test ScriptLights.AManyLightKeepsItsInverseSquareFalloff. CB town.lua ROOM_LIGHT 40 (x 0.3) so the rooms stay lit with the real falloff. [theory: not built]"
purpose: "A light behaves the same whichever pool of slots it lands in."
proof: [engine/src/ScriptLights.cpp, tests/test_lights.cpp, games/chaos_buddies/scripts/town.lua]
source: "Windows proof G593-4e75014fb-lines.txt (PARTIAL)"
related: [lighting/a-lower-lamp-makes-a-softer-pool, lighting/street-lamp-reach-matches-pole-spacing]
---

## How to check it

The G593 recipe at 21:00, with and without KHY_OPTION_G593=before: a pool under each post that fades softly, dark road
between posts, no wide lit band from the houses' room lights. Indoors at frame 780 the rooms are still lit.

## Lesson

When a tuning round changes nothing in the picture, check that the setting reaches the GPU on every path before tuning again.
