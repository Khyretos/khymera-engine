---
id: editor/opening-a-level-is-no-unsaved-change
title: "Opening a level marked the editor as having an unsaved change"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G602]
tags: [editor, levels, undo, save]
what: "Opening a level (Open in Level, the levels list) put a 1 on the Save button with nothing changed."
why: "The open went on the undo list as an ordinary edit, and the badge counts undo steps since the last save."
how: "UndoStack::pushOpened: the open stays undoable (undo brings back the level open before) but a saved editor stays saved; unsaved edits made before the open still count."
purpose: "The Save badge only says something when there is something to save, as in other editors where opening a file is no change."
---
Proof: Chaos Buddies editor, Assets > levels > arena.level.json > Open in Level, before (badge 1) and after (no badge) on the same head. Test EditorEdits.OpeningSomethingKeepsASavedSceneSavedButCanBeUndone.
