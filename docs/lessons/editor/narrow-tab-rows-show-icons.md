---
id: editor/narrow-tab-rows-show-icons
title: "A tab row too narrow for its names shows the icons, the names in the tips"
area: editor
kind: fix
status: queued
date: 2026-12-07
tasks: [G351]
tags: [editor, tabs, docking, polish]
what: "The panel audit (EP-5): in a narrow bottom panel the tabs were cut to Rigi..., Scri..., Perf..., which name nothing."
why: "A cut word is worse than an icon: the icon is whole and every tab already has one."
how: "gui::begin measures each docked tab with its whole name; when the row's tabs need more than the row has, every tab with an icon is drawn as its icon alone (same ### id, so place and settings stay) and its name becomes its tooltip."
purpose: "Every tab stays recognisable at any panel width."
---
Code: engine/src/backends/imgui/GuiImGui.cpp (begin), EditorUi.cpp (tabTips falls back to the name).
