---
id: editor/the-ui-tab-sets-the-game-area-it-draws
title: "G760 again: the UI origin stayed at y 214 while the UI tab's frame sat at 370"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G760]
tags: [ui, editor, frame-order]
what: "BUILD g43 on b302d76a4, with the same-frame follow fix in: after Ctrl+J closed the bottom panel, the UI tab's frame moved to y 370 but the trace's UI origin stayed at 214 for the whole time the panel was closed."
why: "Not found from the code alone: the shell sets the game area from the same uiTabViewport() call, yet the UI kept the old place. The page that draws the frame never set the area itself."
how: "EditorUiTab: right after uiTabViewport(), the page sets the game area to the frame it draws (when it differs) and calls UiModule::followGameArea(). KHY_UI_TAB_TRACE lines now also give the game area, so a rerun shows which of the two was stale."
purpose: "The rect a UI is drawn in comes from the code that draws it."
---
Proof: the G760 card-shown run: every trace line has frame == area == ui origin, also after each Ctrl+J.
