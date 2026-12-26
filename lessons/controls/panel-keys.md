---
id: controls/panel-keys
title: Backtick hides the panel, F1 brings the mouse, the editor gives the panels back
area: controls
kind: direction
status: queued
date: 2026-11-21
tasks: [218, 218g]
tags: [keys, backtick, f1, f2, editor, panel, mouse, console]
what: "F1 toggled the developer panels, so the mouse had no obvious key and the scenario panel could not be hidden; after F2 (editor) and back, the bottom bar (Rigid body, Performance, Network, Scripts, Lua) stayed for good."
why: "Kees: like the console in Morrowind and the Bethesda games, the key left of 1 should toggle the menu; F1 is for the mouse when it disappears. The editor switched the developer panels on and never switched them back."
how: "DemoPanelModule: the key left of 1 (scancode grave) hides and shows the settings and scenario panel; with Ctrl, in developer builds, the developer panels. InputModule: F1 joins F6 on cursor.free (the mouse comes back, a click in the game takes it back). DemoControls: previous scene moves from that key to Page Up (Tab stays next scene). EditorModule: remembers whether the developer panels were on when it opened and restores that when it closes."
purpose: "One key hides the menu, one key frees the mouse, and leaving the editor leaves the screen as it was."
kees: "the console in Morrowind or Bethesda game that you press the wave button or the back tick, should be the one to close the menu, not F1. F1 should be reserved for the mouse to make it appear on screen when it disappears."
source: Kees voice notes 7 and 29, 2026-11-21 (tasks 218-8, 218-9)
settings: []
proof: [tests/test_demo_controls.cpp]
related: []
---

## How to check it

Any demo: backtick hides and shows the F3 panel; F1 frees the mouse; Ctrl+backtick the developer
panels (developer builds); F2 twice leaves no bar at the bottom; Page Up is the previous scene.
Seen on a screen by Kees only.

## Lesson

Give each job its own key and put things back as you found them when a mode closes.
