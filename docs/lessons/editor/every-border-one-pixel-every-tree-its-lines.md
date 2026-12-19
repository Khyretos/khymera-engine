---
id: editor/every-border-one-pixel-every-tree-its-lines
title: "Every border one pixel, the Scene toolbar in panel grey, every tree with its lines"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, ui, style, tree]
what: "At twice the size ImGui's ScaleAllSizes made every border 2 px (1 x 2.0), tooltips pushed fs*0.09 px and the error note 2 px; the Scene view's toolbar strip was a child that filled with the see-through ChildBg, so the black gap showed; the Studio and Clip Viewer bone lists and the Animation states were trees with no guide lines."
why: "User 19 Dec 16:09 NL: borders of all windows 1 pixel, the sides look thicker; the toolbar black on black; every tree view needs the lines, icon centred next to them."
how: "EditorUi.cpp bordersOnePixel after ScaleAllSizes; tooltip and error note borders 1. The strip pushes the theme's WindowBg as WindowBg and ChildBg. khy/PanelEdges.h edges::treeRows(depths) says which lines pass each row; ui::treeGuide draws them; Project, bones and states use it. check_panel_style.py rules 4-6 enforce all three."
purpose: "One look in every panel, kept by a check rather than by memory."
proof: [engine/include/khy/PanelEdges.h, engine/src/backends/imgui/EditorUi.cpp, tests/test_panel_edges.cpp, tools/ci/check_panel_style.py]
source: "EDITOR, user messages 19 Dec 16:09 NL"
---

## How to check it

Editor at 200% (a 4K screen): panel sides, tooltips and the error note are one pixel. The toolbar over the Scene view
is the panels' grey. Animation > Clip Viewer > Bones, Studio > Bones and Keep still while held, and the Animation
panel's states show lines from each parent to its rows, each dash ending just before the row's dot, box or icon.
`python3 tools/ci/check_panel_style.py` passes.
