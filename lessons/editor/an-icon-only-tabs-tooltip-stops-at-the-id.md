---
id: editor/an-icon-only-tabs-tooltip-stops-at-the-id
title: "An icon-only tab's tooltip stops at its id"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G351]
tags: [editor, tabs, tooltip, imgui]
what: "Hovering the Rigid bodies tab in a narrow bottom row drew its raw ImGui id (\"###Rigi...\") beside the tab, under the tooltip."
why: "Row 39 recheck on a5bb6ba30, 20 Dec (shot row39-0-before)."
how: "A tab too narrow for its name is titled \"<icon>###Name\" (G351 EP-5), with no space before the id. ui::tabTips took the title up to its first space as the tooltip's icon, so the icon carried \"###Rigid\". New ui::titleIcon(windowName) stops at the first space or the \"###\", whichever comes first; tabTips uses it."
purpose: "No ImGui id ever shows on screen."
proof: [engine/src/backends/imgui/EditorUi.cpp, tests/test_editor_edits.cpp]
source: "EDITOR, recheck find 20 Dec"
---

## How to check it

Narrow the bottom panel until its tabs turn to icons, hover the Rigid bodies tab: the tooltip shows the icon and "Rigid bodies", nothing with "###". Test EditorUi.ATabsTooltipIconNeverTakesTheWindowsId (not run here).

## The lesson

Read a window title's parts with one helper that knows every shape the title takes (with words, icon-only, no icon), not with a search for a space.
