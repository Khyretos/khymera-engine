---
id: editor/an-arrow-step-keeps-the-row-in-view
title: "Up and Down in the Scene tree keep the picked row in view instead of centring it"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G889]
tags: [editor, scene-tree, keys, scrolling]
what: "Each Down press in the Scene tree also scrolled the list up by a row or two: the picked row moved down the screen while the list shifted the other way."
why: "Phone-thread rerun of G889 on dbd4c24c8, 20 Dec (SEEN)."
how: "The arrow step reused the new-pick reveal, which scrolls the row to the list's middle (Kees: picks from elsewhere show in the centre). A key step now sets m_treeKeyStep and only scrolls when the row would leave the list, by just enough to show it, as a file list does; a pick from the view or the search still goes to the middle."
purpose: "Stepping through rows with the keys keeps the list still until the pick reaches its edge."
proof: [engine/src/modules/EditorShellUi.cpp, engine/include/khy/modules/EditorModule.h]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

Click a row in the middle of a long Scene tree and press Down a few times: the highlight moves down, the list stays still. At the bottom edge the list scrolls by one row per press. Pick something in the scene view: the tree still brings it to the middle. Not run here.

## The lesson

A scroll rule made for jumping to something far away is wrong for stepping one row: the keys want the list to stay put.
