---
id: editor/a-hidden-group-shows-no-handles
title: "A hidden group shows no move handles"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, groups, gizmo]
what: "BUILD's proof on 5f6dd2289: a group with its eye off (g2_hidden) still drew its move gizmo over nothing."
why: "LIST's read of BUILD proof-1e-47-5f6dd2289."
how: "EditorModule::groupGizmo gives no target when every model (instanceVisible) and light (itemHidden) in the group is hidden; a partly hidden group still moves everything it holds. Arrow nudges then say the group is locked, hidden or can't move."
purpose: "Handles show only for what you can see."
proof: [engine/src/modules/EditorModule.cpp]
source: "EDITOR, BUILD proof 19 Dec"
---

## How to check it

proof-recipe.md "Group line and editor.camera look (BUILD 47-A, 47-C3)": hide g2_hidden, pick it: no gizmo.
