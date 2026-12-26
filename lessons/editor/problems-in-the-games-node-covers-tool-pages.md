---
id: editor/problems-in-the-games-node-covers-tool-pages
title: "Problems tabbed in the game's own node drew over the Voxels tool page"
area: editor
kind: fix
status: queued
date: 2026-12-07
tasks: [164b]
tags: [editor, layout, docking, problems, tool-page, voxels]
what: "A saved layout had no bottom panel: Problems, Output and the Scene view were tabs in the middle node. The Procedural view lays its tool page (Voxels) over that node, and the docked Problems tab was drawn on top of it."
why: "The tool page's host window is NoBringToFrontOnFocus, so any docked tab in the middle node stays above it."
how: "On the layout check (second frame), Problems or Output docked in the central node is moved into a new bottom split under it, the rest of the layout kept (EditorModule.cpp, next to the Project panel check)."
purpose: "Tool pages in the Animation, Graph, Procedural and Assets views are never covered by a docked panel."
---
Repro (hard tasks): voxels-problems-overlap-layout.ini as layout.ini, KHY_EDITOR_RUN=60:view.voxels at 1700x1100 in voxel_demo.
The log says "Problems/Output were tabs in the game's own place: back in a bottom panel under it" when it repairs one.
