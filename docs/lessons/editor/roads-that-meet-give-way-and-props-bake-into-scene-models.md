---
id: editor/roads-that-meet-give-way-and-props-bake-into-scene-models
title: "Roads that meet are baked together: the narrower gives way, props become scene models"
area: editor
kind: technique
status: queued
date: 2026-12-19
tasks: [G781]
tags: [editor, paths, roads, junctions, props, scene-content]
what: "Bake all roads bakes every path knowing the others: where two meet, the narrower stops at the wider one's edge and lies 1.5 cm lower, and pavements open or stop where the other road comes in. The street kind adds a pavement and kerb each side. Rows of any Assets model along a path are placed as ordinary scene models."
why: "Two roads baked alone overlap in one plane and flicker where they meet, and a street needs kerbs and lamps. Only terrain comes from scripts (Kees 19 Dec), so lamps and posts along a road must be scene models the editor can pick and delete one by one."
how: "splineRoadMesh takes SplineCrossing {other, giveWay}: samples on a road it gives way to are cut and the road lowered; pavement quads whose strip centre lies on another road are left out. splinePropPlaces spaces places by distance, out past road and pavement, facing set by turn plus a seeded random turn. The editor adds each as addEditorModel, bottom on the ground, keys kept in the row."
purpose: "Draw a T-junction of streets with kerbs and a row of street lamps in a few clicks, with no overlap, and still delete or move any single lamp."
proof: [engine/src/Spline.cpp, engine/src/modules/EditorPathsUi.cpp, tests/test_spline.cpp]
source: "EDITOR, LIST G781 step 3, 19 Dec"
---

## How to check it

proof-recipe.md "G781 step 3 junctions, kerbs, props". Tests Spline.AT_JunctionJoinsWithNoOverlap,
Spline.AStreetHasAKerbAndAPavementEachSide, Spline.PropsStandInRowsAlongThePath, Spline.PathsFileKeepsPavementsAndRowsOfProps.

## Keep in mind

Who gives way is decided by width alone, so two roads of one width give way by list order. A pavement written with 0
width must still be written when its kind has one by default (street), or reading it brings the 2 m back.
