---
id: editor/kit-pieces-snap-corner-to-corner
title: "Kit pieces moved with the arrows snap corner to corner"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, gizmo, snapping, kit, usability]
what: "Synty road tiles and walls could only be lined up by typing positions: the move handle snapped to grid steps, and a tile's origin sits at a corner, so pieces never met edge to edge by dragging."
why: "Tester usability log 19 Dec row 16."
how: "Toolbar toggle Snap to corners (prefs cornerSnap): while the move arrows drag a model, its nearest bounds corner jumps onto a corner of a shown model within a tenth of its size (max 0.5 m); a yellow square marks it. boxCorners and cornerSnap in khy/EditorEdits.h."
purpose: "A street of modular pieces is laid by dragging, with no gaps or overlaps."
proof: [engine/src/EditorEdits.cpp, engine/src/modules/EditorViewport.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, tester usability log 19 Dec"
---

## How to check it

proof-recipe.md "Corner snapping (row 16)". Test EditorEdits.ATileNearAnotherSnapsCornerToCorner.
