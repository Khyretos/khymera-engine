---
id: editor/delete-says-when-a-box-was-made-twice-and-undo-keeps-sleepers
title: "Delete says when a box was made twice; its undo puts woken bodies back to sleep"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, delete, undo, physics, usability]
what: "Deleting one invisible wall took two rows away with no word why, and deleting a floor woke 108 bodies that stayed awake after Ctrl+Z."
why: "Tester usability log 19 Dec row 39 (the renumbering part was fixed earlier with stable body numbers)."
how: "A static body is deleted by its key (place and size in cm), so a box a script made twice in the same place goes twice: the status line now says how many went. The delete step keeps the bodies awake before it; its undo, while paused, puts every body that woke since back to sleep."
purpose: "A delete and its undo leave the level as it was, and the count of rows that go is explained."
proof: [engine/src/modules/EditorBuilderUi.cpp]
source: "EDITOR, tester usability log 19 Dec"
---

## How to check it

proof-recipe.md "Delete and undo of a floor (row 39)".
