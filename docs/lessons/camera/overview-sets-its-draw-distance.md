---
id: camera/overview-sets-its-draw-distance
title: A camera far above sets its own draw distance
area: camera
kind: fix
status: merged
date: 2026-11-15
tasks: [162d]
tags: [camera, far plane, range, overview, black screen, map view]
what: "The world builder's dungeon was black from above on the PC through three rounds: the camera draws 100 m by default and the overview camera was further than that from most of the dungeon."
why: "With POLYGON_Dungeon's real tile size the dungeon is about 165 m across and the overview camera 120 m up; everything past 100 m is clipped. The cloud's 4 m stand-in blocks kept it just inside, so cloud pictures looked fine."
how: "Before holding an overview, camera.range(distance to the look point + 0.75 x the place's width, x 1.2, at least the normal range); camera.range(normal) again when the player walks in (depth stays finer up close)."
purpose: "Any shot from far away: a map view, a level reveal, a build or strategy camera, a drone, the editor flying high."
settings:
  - name: camera.range
    default: 100 m
    range: 10 to 20000 m
    does: "How far the camera draws (the far plane)."
  - name: overview reach
    default: "|pos - look| + 0.75 x width, x 1.2"
    range: Lua (wfc_world.lua holdOverview)
    does: "Covers the far corner of the place with a margin."
proof: [demos/wfc_demo/scripts/wfc_world.lua]
---

## What happened

Three rounds of "the dungeon is near black from above" (tasks 162, 162c):
first the mood (a black sky gives no ambient), then the ceilings (hidden
until you walk in). Both were real, but the PC still showed black. The
cloud never did: its stand-in blocks are 4 m, the Synty tiles about 5 m, and
that pushed the overview camera past the 100 m the camera draws.

## The fix

`holdOverview()` sets `camera.range` to reach the far corner before
`camera.hold`, and `walk()` puts the normal range back. A 17 x 14 block
dungeon (about 200 m across) now shows whole from above in the cloud too.

## How to check it

`KKE_OPTION_SIZE=15x12 KKE_OPTION_FILL=2 KKE_FIXED_DT=60
KKE_SHOTS=100:big.png KKE_QUIT_AT_FRAME=105 ./wfc_demo`: the whole dungeon
is drawn, to the far wall.

## Lesson

When something is black only on the machine with the real assets, measure
the distances first: a bigger asset moves the camera, and the far plane
clips without a word. A camera that goes far up sets its own draw distance
and gives it back afterwards.

## Soucouyant result (2026-11-15)

Merged with 162d (PC batch 17, HEAD 3e7b40c5, 3002 pass): the dungeon shows from above and the sky spike is gone.
