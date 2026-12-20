---
id: editor/undo-says-what-came-back-in-the-status-bar
title: "Undo says what came back in the status bar too"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G931]
tags: [editor, undo, status-bar]
what: "After Del then Ctrl+Z the status bar kept \"Deleted SM_Env_Bush_03.fbx #309 ...\"; the \"Restored ...\" banner showed only at the top of the Assets panel, so with the Scene tree in front the undo looked like it had failed."
why: "Shadow-desktop proof of G931 on f6489df32, 20 Dec (SEEN)."
how: "Delete's words reach the status bar through the commands' `said` (m_builderNote to m_status); Undo and Redo did not, and Ctrl+Z / Ctrl+Y called undo() and redo() straight. edit.undo and edit.redo now pass their note on as Delete does, and the keys run those commands."
purpose: "The status bar never contradicts what is on screen."
proof: [engine/src/modules/EditorShellUi.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

Delete a bush, Ctrl+Z: the status bar reads "Restored ...: it is back (Ctrl+Y deletes it again)." Ctrl+Y: "Done again: Delete ...". Not run here.

## The lesson

A key and its menu command run the same code: the menu's extras (here the status line) are lost when a key calls the function underneath.
