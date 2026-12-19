---
id: editor/the-scene-and-tree-menus-offer-the-same-and-the-ground-has-one
title: "The scene and tree menus offer the same, and the ground has a menu"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, menus, picking, project-panel]
what: "Tester on 5f6dd2289: no empty-ground menu; the sky picked a sky dome mesh; the tree menu had no header or Hide/Lock; the Project folder menu had no header, Delete or Duplicate, and offered Rename on empty space."
why: "BUILD click recheck 19 Dec 18:13Z relayed by the coordinator."
how: "groundAt + ##groundMenu (Add here, Paste here via pasteClipboard(at), Find overlapping); pickAt skips meshes whose box holds the camera; tree menu gets the label and Hide/Lock; folderMenuItems(dir, onRow); moveToTrash takes folders; duplicateInProject."
purpose: "Every thing and every empty spot answers a right-click with the same useful set."
proof: [engine/src/modules/EditorViewport.cpp, engine/src/modules/EditorFilesUi.cpp, tests/test_editor_shell.cpp]
source: "EDITOR, BUILD click recheck 19 Dec"
---

## How to check it

proof-recipe.md "Popups, tab join, ground menu". Test EditorShell.DeleteMovesAFileOrFolderToTheBinAndUndoPutsItBack.
