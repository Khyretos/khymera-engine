---
id: editor/hiding-panels-never-hides-the-games-ui
title: "Closing the editor's panel area never hides the game's own UI"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G760]
tags: [editor, ui view, rmlui, panels, ctrl+j]
what: "In the UI view, after Ctrl+J closed the bottom panel, the guide card and its picked outline were missing; the trace showed the frame at 284,276 and the UI origin stuck at 284,174."
why: "Ctrl+J (togglePanelArea) hid every module's renderUi, the UiModule too. Hidden, the game's UI was never laid out again, so its origin stayed where the open panel had left it and nothing was drawn. Two earlier fixes moved the area, not the cause."
how: "togglePanelArea and View > Toggle Module Panels skip modules with playerUi() (UiModule's menus and HUD): only developer panels hide."
purpose: "Editor panel toggles change the editor's panels only; the game's menus and HUD keep being laid out and drawn."
---
Found by reading after the PC trace (G760-179adf965-lines.txt): UiModule::followGameArea and renderUi both need the module's renderUi to run (m_laidOut). Follows editor/the-ui-tab-sets-the-game-area-it-draws.
