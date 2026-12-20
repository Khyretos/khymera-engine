---
id: editor/scene-tree-keys-ctrl-z-in-the-filter-and-shift-arrows
title: "Scene tree keys: Ctrl+Z in the filter undoes the scene, Shift+Down grows the pick"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G889]
tags: [editor, scene-tree, keyboard, undo, multi-pick]
what: "After typing in the Scene tree's filter field Ctrl+Z did nothing to the scene; Shift+Down in the tree did not grow the pick (the tree had no Up/Down keys at all)."
why: "Shadow-desktop proof of G889 on f6489df32, 20 Dec (SEEN)."
how: "An active ImGui text field asks for the Ctrl+Z and Ctrl+Y routes itself (InputText calls Shortcut with its own id, score 300 over the editor's global 100), even with nothing to undo, so shortcuts() never saw them while the filter had the cursor. The filter now keeps no undo (NoUndoRedo), notes that it had the keyboard (m_filterTyping), and shortcuts() runs edit.undo / edit.redo for those keys typed in it. treeArrowKeys(): Up/Down move the pick a row through the rows as last drawn (m_rowOrder, the rows Shift click uses); Shift+Up/Down pick every row from the anchor (last plain or Ctrl click or plain arrow) to the row reached (khy::listRange), so the pick grows one way and shrinks back the other; the tree scrolls to it without the new-pick flash. Only while the tree has the keyboard and no text field is typed in."
purpose: "The keys that pick and undo in every file manager and editor work in the Scene tree too."
proof: [engine/src/modules/EditorShellUi.cpp, engine/include/khy/ListStep.h, tests/test_list_step.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

ListStep.AShiftRangeRunsFromItsAnchorToTheCursorEitherWay and ListStep.AShiftRangeWithoutItsAnchorStartsAtTheCursor pass. In the editor: move a box, type "bush" in the tree's filter and, with the cursor still there, press Ctrl+Z: the box goes back and the status bar says so. Click a row, Shift+Down twice: three rows picked; Shift+Up once: two. Down alone: one row, the next. Not run here.

## The lesson

A text field that has the cursor takes the editing chords (Ctrl+Z, Ctrl+Y) for itself before any global shortcut; a field that is not a document must give them back on purpose.
