---
id: editor/every-default-panel-reads-on-a-1080p-screen
title: "Every default panel reads on a 1080p screen, and a test holds it there"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G935]
tags: [editor, layout, panels]
what: "Nothing checked the default layout on a generic 1920 x 1080 monitor. An old layout's 5% share made the inspector 255 px there, too narrow for a name and three numbers; the side panels' narrowest (15 font sizes) was the only floor."
why: "Kees 19 Dec: a generic 1920 x 1080 monitor must be fully supported (LIST G935, HIGH)."
how: "The inspector's narrowest is 21 font sizes. editor::defaultLayoutRooms works out where each default panel lands, panelNeeds says what each needs, unreadablePanels names the ones short of it; a test runs 1080p at 80-150% text with default and extreme shares, and the editor logs a warning when a window leaves a panel too small."
purpose: "A 1080p user gets a readable editor after Reset Layout and with an old layout, and a change that breaks that fails a test."
proof: [engine/src/EditorShell.cpp, engine/src/modules/EditorModule.cpp, tests/test_editor_shell.cpp]
source: "EDITOR, LIST G935"
---

## How to check it

proof-recipe.md "1080p layout check" (item 8 on 5f6dd2289): the test, then the shadow desktop at 1920 x 1080 with Reset Layout and an old layout file, and no "too small to read" line in the log.
