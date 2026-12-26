---
id: editor/a-shortcut-the-menu-shows-is-bound
title: "Row 62: F1 in the Code view did nothing, and Docs opened hidden behind the code"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: ["62", G348]
tags: [editor, shortcuts, docking, docs]
what: "Windows PC on e9955afe5: Help > Docs on This said F1, but F1 showed nothing; the menu item opened a Docs tab whose page stayed behind the Code page. The same old-layout fault as G348 also left the Assets view's Asset panel over the middle."
why: "The shortcut table had Shift+F1 (manual) but no plain F1 row for docs.help. G348's first-draw check listed five panels by hand, so Docs, Asset, Timeline and the other bottom panels an old layout had left in the game's own node stayed there, under the Code page or over a view's middle."
how: "EditorShellUi shortcuts: { 0, F1, docs.help }. G348's check moved to EditorViews.cpp (bottomPanelsOutOfTheMiddle) and walks viewWindows(): every bottom panel (middle false) found in the central node the first frame it exists goes in with Problems; the middle tools stay where toolPage() docks them."
purpose: "Every key a menu shows runs its command, and no bottom panel can hide in the middle."
---
Proof: Code view, cursor on physics.box, F1: Docs opens on it in the bottom panel, in front. An old layout with Asset or Docs in the middle: they move to the bottom panel on first open (log line "was a tab in the game's own place").
