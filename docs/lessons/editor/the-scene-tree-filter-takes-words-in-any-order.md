---
id: editor/the-scene-tree-filter-takes-words-in-any-order
title: "The Scene tree's filter takes each word in any order, as the Assets filter does"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G922]
tags: [editor, scene-tree, filter, search]
what: "The Scene tree filter did not find \"sign road\" for SM_Prop_Sign_Road_01, while the Assets filter did after G922. The tree still wanted one exact run of text."
why: "Phone-thread checks on f6cf67b52, 20 Dec (SEEN)."
how: "G922 gave khy::matchesEveryWord to the Assets filter only. The tree's row filter (name, kind group, then the model's or light's group) and its node test now use it too, on the row's words together: \"models sign\" or a group name plus a word also find a row."
purpose: "Every filter box in the editor reads what you type the same way."
proof: [engine/src/modules/EditorShellUi.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

EditorEdits.AFilterFindsEveryWordInAnyOrder passes. On KD, type "sign road" into the Scene tree filter: SM_Prop_Sign_Road_01 is listed. "road sign" lists it too, and "Street test" still lists its group's rows. Not run here.

## The lesson

When a fix changes how one filter reads its words, look for every other filter box: people expect them all to read the same.
