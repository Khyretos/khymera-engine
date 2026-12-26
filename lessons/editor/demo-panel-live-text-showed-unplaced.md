---
id: editor/demo-panel-live-text-showed-unplaced
title: "The demo panel's live readouts showed as a word-wrapped column while the panel was hidden"
area: editor
kind: fix
status: queued
date: 2026-12-07
tasks: [rule]
tags: [editor, demo-panel, rmlui, pf6c, scene-view]
what: "PC n106, cloth_demo in the editor: a column of unreadable stacked words at the top left of the Scene view."
why: "PF6c draws the panel's live readouts in their own small document, placed over their rows only in refresh(). A hidden panel (the editor open, KHY_HIDE_UI) skips refresh(), so that document stayed visible at its unplaced default: every readout at 0,0 with no width, one word per line."
how: "draw() hides the live document with the panel, and its clip starts display: none until refresh() places it (DemoPanelModule.cpp, demo_panel_live.rml)."
purpose: "A second document drawn over another must be shown and hidden with it, and start hidden until it is placed."
---
Before and after: cloth_demo with KHY_EDITOR=1, the Scene view's top left corner.
