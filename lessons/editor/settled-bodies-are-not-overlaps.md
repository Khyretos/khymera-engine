---
id: editor/settled-bodies-are-not-overlaps
title: "Things the physics has settled are not overlaps"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G924]
tags: [editor, physics, settle-check, overlap]
what: "Find overlapping things on the KD level reported \"200+ overlapping pairs\": 104 of the first 200 were things standing on invisible floors, and many more were pieces of the meteor-broken house lying on each other. The list stopped at 200, so one real overlap could not be seen go away."
why: "Shadow-desktop proof of G924 on f6489df32, 20 Dec."
how: "The check counted any pair whose boxes go 3 cm into each other where one can move. A body asleep in the physics has already settled where it is: it bursts out of nothing on Play. OverlapBox gets `resting` (dynamic, asleep, not a copy the editor holds still), and overlappingBoxes needs one box that moves and is not resting."
purpose: "The settle check lists only what will really jump apart on Play."
proof: [engine/src/EditorEdits.cpp, engine/src/modules/EditorViewport.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

proof-recipe.md "G924 r2 settle check without resting things". Test EditorEdits.TheSettleCheckFindsPropsPlacedIntoEachOther (not run here).

## The lesson

Ask the physics what it already knows (asleep = settled) before judging contacts by their boxes: bounds of things at rest always touch.
