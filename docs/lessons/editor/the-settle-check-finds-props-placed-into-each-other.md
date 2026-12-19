---
id: editor/the-settle-check-finds-props-placed-into-each-other
title: "The settle check finds props placed into each other; F into a house cuts away"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G924]
tags: [editor, physics, breakables, framing, usability]
what: "Shed furniture burst out on Play with no warning, F on it put the camera in the roof, and its Inspector showed no collision and \"Moving: awake\" while paused."
why: "LIST tier-1 row G924; tester usability log 19 Dec row 31."
how: "overlappingBoxes (separating axes on turned boxes, a sweep on x, same breakable and never-moving pairs left out) runs from right-click > Find overlapping things and picks the first moving one. frameSelection casts a ray back to the camera and turns Cut away on when walls are in the way. The Breakable section says Collision and paused."
purpose: "Overlaps are found and fixed in the editor before Play, and things inside houses can be framed and read."
proof: [engine/src/EditorEdits.cpp, engine/src/modules/EditorViewport.cpp, engine/src/modules/EditorWatchUi.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, LIST tier-1 rows 19 Dec"
---

## How to check it

proof-recipe.md "Settle check, framing inside (G924)". Test EditorEdits.TheSettleCheckFindsPropsPlacedIntoEachOther.
