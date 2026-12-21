---
id: editor/a-lightmap-draws-the-copies-that-are-there
title: "A lightmap still draws the copies that are there when some are gone"
area: editor
kind: fix
status: queued
date: 2026-12-21
tasks: [87]
tags: [editor, lightmaps, scenes]
what: "One copy missing from a baked lightmap's record (37 of 639 in the CB arena) left the whole level on live light: the unwrap depends on every copy in order, so the game gave up. The log only said to bake again, and the editor baked copies that its script later moves, so they were never where the bake had them."
why: "Row 87 editor part round 2 (LIST, proof phone P12): A and B looked the same because the game never drew the picture."
how: "The record keeps each copy's key, model and place (khy/LightmapPlaces.h). A copy still missing after 30 s is laid out from its model at its kept place, so the copies that are there keep their own atlas spots and are drawn. The log names the missing copies. Bake leaves out copies their script drives or parents."
purpose: "A level baked in the editor shows its lightmap in the game even when a few copies are gone, and the log says which ones and what to do."
proof: [engine/src/Lightmap.cpp, engine/src/modules/ScriptIds.cpp, engine/src/modules/EditorLightsUi.cpp, tests/test_lightmap.cpp]
source: "EDITOR, row 87 editor part round 2 on 23ff9c932"
---

## How to check it

`khy_tests --gtest_filter=Lightmap.*` (AMissingCopyIsLaidOutFromItsPlaceAndTheOthersKeepTheirSpots), then
proof-recipe.md "Row 87 round 2": re-bake the CB arena, the log names any copy that is not in the game, the game
draws the rest with the picture, A and B differ.

## The lesson

A picture whose layout depends on every piece cannot be reused when one piece is gone, unless the record keeps
enough to lay the gone piece out again. Keep what the layout needs (model and place), not only who took part. And
only bake what stands in the game where it stands in the editor: a copy a script moves is not.
