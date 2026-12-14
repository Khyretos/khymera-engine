---
id: editor/tab-labels-that-change-need-triple-hash
title: "A tab whose label changes keeps its id with ###, and the status bar's right side gives way"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G351]
tags: [editor, imgui, ids, tabs, status bar, narrow]
what: "Narrow Animation Studio: clicking Object left you on Clips (the G351 fix's regression). At 1100-1200 px the editor status bar cut the build stamp off at the right edge."
why: "The tab label shows the name only once the tab is open, and with '##st' the whole label is part of the ImGui id, so a click opened a tab whose id then changed. The bar's right group was placed whole, whatever the room left."
how: "EditorStudioUi tabs use '###st<i>' (the id is only what follows ###). EditorShellUi: when the right group doesn't fit after the left items, the renderer, then the frame rate, then the game name give way; frame time and the build stamp stay."
purpose: "Any ImGui item whose visible label can change uses ### for its id; a bar's lower-value items give way before its proof stamp does."
---
Windows PC 5d4b9a34d finds (G351 FAIL, stamp cut). Follows editor/narrow-tabs-keep-the-open-ones-name.
