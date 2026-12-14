---
id: editor/the-game-ui-follows-a-moved-view-the-same-frame
title: "G760: the game UI drew one frame at the old place after a bottom panel toggle"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G760]
tags: [ui, rmlui, editor, frame-order]
what: "BUILD trace on 18d740028 (KHY_UI_TAB_TRACE=1): at every bottom-panel toggle the UI origin was last frame's view rect, so the game's UI and the UI tab's picked outline sat at the old place for one frame."
why: "UiModule places its context from Application::gameArea() in its renderUi, which runs before the editor's renderUi moves the game area (setGameArea) for the same frame."
how: "UiModule::placeContext() holds the placing (origin, size, dp ratio); the editor calls UiModule::followGameArea() right after setGameArea. A move only shifts the origin; a new size or dp ratio lays the context out again (one extra RmlUi Update, only on that frame)."
purpose: "A UI drawn by one module in a rect another module sets the same frame is placed after the rect is set."
---
Proof: KHY_UI_TAB_TRACE=1 on the UI tab, toggle the bottom panel (Ctrl+J) a few times: each line's frame and ui origin match.
