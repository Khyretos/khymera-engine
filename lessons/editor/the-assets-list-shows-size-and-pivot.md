---
id: editor/the-assets-list-shows-size-and-pivot
title: "The Assets list shows each model's size and where its pivot sits"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G926]
tags: [editor, assets, thumbnails, usability]
what: "30 Synty road tiles looked alike in the Assets panel, and nothing said their pivot was a corner, so typed positions never lined up and turning swung them about a corner."
why: "LIST row G926; tester usability log 19 Dec rows 15 and 16."
how: "ThumbnailModule keeps each model's box (boxOf, saved as <picture>.box beside the cached PNG). List rows show the size in metres; tips add pivotSpot (EditorEdits). An orange dot marks the pivot of a picked or dragged model."
purpose: "You can tell similar kit pieces apart and see what point you move and turn."
proof: [engine/src/modules/ThumbnailModule.cpp, engine/src/EditorEdits.cpp, tests/test_editor_edits.cpp, tests/test_thumbnails.cpp]
source: "EDITOR, LIST rows 19 Dec"
---

## How to check it

proof-recipe.md "Asset sizes and pivots (G926)".
