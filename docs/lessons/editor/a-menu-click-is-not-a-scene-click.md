---
id: editor/a-menu-click-is-not-a-scene-click
title: "A click on a menu over the scene view is not a click in the scene"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G781]
tags: [editor, paths, input, menus]
what: "While a path was being drawn, picking an item in a right-click menu over the scene view also added a point to that path where the menu item was (41 m -> 81 m -> 136 m)."
why: "Shadow-desktop proof of G781 item 15 on f6489df32, 20 Dec."
how: "The Paths overlay took any left click inside the view's rectangle (gui::isMouseClicked plus a rectangle test), menus and popups over it included. It now takes only a press the scene view itself took (m_click: set by the scene's input handler only when no menu, popup or panel wants the mouse), as picking does."
purpose: "One click does one thing."
proof: [engine/src/modules/EditorPathsUi.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

proof-recipe.md "G781 r2 a menu click adds no point". Not run here.

## The lesson

Scene-view tools read the scene's own click, never the raw mouse button: ImGui's windows over the view keep their clicks only if every tool asks the same gate.
