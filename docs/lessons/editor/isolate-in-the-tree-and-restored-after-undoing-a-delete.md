---
id: editor/isolate-in-the-tree-and-restored-after-undoing-a-delete
title: "Isolate in the Scene tree's menu; undoing a delete says Restored"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G923, G931]
tags: [editor, scene-tree, undo, usability]
what: "A house's right-click menu in the Scene tree had no Isolate, and after Ctrl+Z on a delete the banner said \"Undone: Delete ...\", which read as if the thing had gone."
why: "LIST rows G923 and G931 remainders; tester usability log 19 Dec rows 30 and 39."
how: "The tree's menu has Isolate / Show Everything for models, bodies and breakables (picks the row, then setIsolated). EditorModule::undo writes \"Restored <thing>: it is back\" when the step taken back was a Delete."
purpose: "What the editor says after an action matches what happened to the thing."
proof: [engine/src/modules/EditorShellUi.cpp, engine/include/khy/modules/EditorModule.h]
source: "EDITOR, LIST rows 19 Dec"
---

## How to check it

proof-recipe.md "Tree Isolate, Restored banner (G923, G931)".
