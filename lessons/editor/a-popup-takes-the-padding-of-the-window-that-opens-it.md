---
id: editor/a-popup-takes-the-padding-of-the-window-that-opens-it
title: "A popup takes the padding of the window that opens it"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, style, imgui, popup, docking]
what: "Kees: the Scene view's right-click menu looked cut off, no margins, title on the border. The Scene view pushes WindowPadding 0 for its picture and opened the menu inside that push. Also a 1 px dark line between its tab and toolbar."
why: "Kees 19 Dec 18:09Z and 18:10Z; tester crops on 5f6dd2289."
how: "gui::pushPopupPadding gives every popup, menu, submenu and dialog at least the theme's padding (1 x 0.75 font sizes) whatever was pushed. The line: ImGui clips content 1 px under the tab row (FrameBorderSize), a row a panel's background covers; gui::begin fills it for panels without one."
purpose: "Every menu reads whole and the Scene view's tab joins its toolbar, in every panel."
proof: [engine/src/backends/imgui/GuiImGui.cpp, tools/ci/check_panel_style.py]
source: "EDITOR, Kees 19 Dec"
---

## How to check it

proof-recipe.md "Popups, tab join, ground menu": right-click a thing and the ground in the Scene view; the menus have
room on every side; no dark line under the Scene view tab. check_panel_style rules 8 and 9 keep it.
