---
id: editor/the-click-that-focuses-the-window-acts
title: "The click that focuses the editor acts; Esc closes dropdowns; the brush needs its tab"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G899]
tags: [editor, input, sdl, usability, undo, groups, terrain]
what: "The first click often did nothing: SDL drops the click that focuses a window unless SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH. Also Esc left dropdowns open (ImGui needs keyboard nav for it), the terrain brush worked with its tab hidden, Put in group took one of the pick, the filter missed groups, the delete banner stayed after undo."
why: "Editor usability log rows 1, 4, 8, 17, 18, 36, 37, 42, 45, 46 (tester on the KD editor, 19 Dec)."
how: "Window.cpp sets the click-through hint; DebugUi closes the top non-modal popup on Esc and locks the key for the frame; m_terrainTabShown gates the brush, Esc over the view puts it down; groupPicked; filter by group name; Edit > Undo History; undo/redo write the banner; a picked body's turned box drawn thick; a note when Outlines are off."
purpose: "A click, a key or a pick always does what it shows, the first time."
proof: [engine/src/backends/sdl/Window.cpp, engine/src/backends/imgui/DebugUi.cpp, engine/src/modules/EditorTerrainUi.cpp, engine/src/modules/EditorShellUi.cpp, engine/src/modules/EditorViewport.cpp]
source: "EDITOR, tester usability log 19 Dec (editor-usability-1219.md)"
---

## How to check it

proof-recipe.md "Click fails batch 1".
