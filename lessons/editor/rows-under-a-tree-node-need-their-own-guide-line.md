---
id: editor/rows-under-a-tree-node-need-their-own-guide-line
title: "Rows under a tree node need their own guide line"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, style, tree, imgui]
what: "Kees, Clip Viewer: a tree view of tabbed rows with no connecting lines. The theme's lines (DrawLinesToNodes) reach only child tree nodes, so clips, materials, texture and file rows under an open node stood alone."
why: "Kees 19 Dec 18:02Z via the coordinator; the 16:09 NL rule: every tree view has guide lines."
how: "gui::treeLeafItem / gui::treeLeafLine draw ImGui's own dash to a plain row (TreeNodeDrawLineToChildNode) and stretch the node's line down to it. Used in the Clip Viewer clip list, Materials, Surfaces, the Studio file list and unmatched bones, JSON fields, the hand's bones. check_panel_style rule 7 fails any tree node whose rows skip it."
purpose: "Every tree in the editor reads as a tree, and a new one can't ship without lines."
proof: [engine/src/backends/imgui/GuiImGui.cpp, tools/ci/check_panel_style.py, engine/src/modules/EditorClipUi.cpp]
source: "EDITOR, Kees 19 Dec"
---

## How to check it

proof-recipe.md "Guide lines on every tree's rows": Clip Viewer clip list, Materials, Surfaces, Studio files show a line
from each folder's arrow down to every row with a dash to its icon.
