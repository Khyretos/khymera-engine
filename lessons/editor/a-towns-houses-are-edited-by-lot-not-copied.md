---
id: editor/a-towns-houses-are-edited-by-lot-not-copied
title: "A town's breakable houses are edited as their layout lots, not copied into the scene"
area: editor
kind: direction
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, houses, layout, kreative-destruction, level-data]
what: "Move into Scene could not take KD's breakable houses: each is a game structure with gardens, medals and sleep built from a layout lot. The editor now edits the lots themselves (View > Town layout): pick a lot's ground in the scene, move and turn it with the gizmo, change building, homes or seed, add, copy, delete, Save and rebuild."
why: "Coordinator 19 Dec: houses (plan, seed and place) must be editable with the rest of the level."
purpose: "Level data stays where the game reads it: the editor edits the file the game builds from, so a house keeps its game rules."
how: "EditorTownUi.cpp reads levels/*.layout.json as ordered JSON (the game's keys kept), draws each lot's ground (streetplan::groundCorners at the file's origin), picks by a click on the ground plane, and gives the gizmo streetplan::lotFrame / lotFromFrame. Each change is one undo step of the lots' text."
proof: [engine/src/modules/EditorTownUi.cpp, engine/src/StreetPlan.cpp, tests/test_street_plan.cpp]
source: "EDITOR G899 follow-up, 19 Dec"
---

## How to check it

KD in the editor, View > Town layout, levels/town1.layout.json. Click a house's lot outline, drag the gizmo 10 m,
Ctrl+Z brings it back, drag again, Save and rebuild: the level restarts with that house at its new place.
