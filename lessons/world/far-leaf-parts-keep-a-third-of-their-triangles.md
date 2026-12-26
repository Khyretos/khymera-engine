---
id: world/far-leaf-parts-keep-a-third-of-their-triangles
title: "Far leaf crowns keep a third of their triangles, not most of them"
area: world
kind: fix
status: queued
date: 2026-12-14
tasks: [G109]
tags: [lod, leaves, trees, frame-rate, performance]
what: "Once the far mips kept their alpha, every leaf card of a far crown passed the alpha test and was shaded, so the 0.7 floor on leaf triangles halved the frame rate at a 320 m birch view (31 fps; 56 fps at 0.35, RX 9070 XT, 1280x720)."
why: "A floor added to stop crowns going bare became a cost after a second fix to the same problem."
how: "kLeafLodMinRatio 0.7 -> 0.35 (engine/src/modules/ModelModule.cpp). Pictures at 20, 60, 150 and 320 m differ from 0.7 in about 1% of pixels or less. KHY_LEAF_LOD_FLOOR=<0..1> tries another value."
purpose: "After fixing how something looks far away, measure the older fix for the same look again: it may now only cost."
proof: [engine/src/modules/ModelModule.cpp]
source: "TASKS G109"
related: [world/far-cards-are-baked-with-the-textures-the-game-uses]
---

## How to check it

`KHY_LEAF_LOD_FLOOR=0.7` against the default, same view, texture cache off (`KHY_TEXTURE_CACHE=0`): compare the pictures and the frame time.
