---
id: editor/the-editor-opens-at-1080p
title: "The editor opens at 1920 x 1080, or what the screen offers"
area: editor
kind: fix
status: queued
date: 2026-12-06
tasks: [G124]
tags: [editor, window, size, start]
what: "Kees 27 Nov: the editor should start at 1080p unless he changed it. It did, but the size was worked out inline in the window code, with no test to show it."
why: "A start size nobody can check is a promise, not a fact: the proof rule needs a test or a picture."
how: "editorWindowSize(screenW, screenH) gives 1920 x 1080, capped at the screen's usable area; Window uses it when KHY_EDITOR=1 and nothing pins the size. A size saved in settings.json still wins. Test WindowSize.TheEditorOpensAt1080pOrWhatTheScreenOffers."
purpose: "The editor opens at the same size on every machine, an ultrawide included, until you change it."
---
Code: engine/src/backends/sdl/Window.cpp (editorWindowSize), engine/include/khy/Window.h.
Trap: on a tiling desktop (Hyprland) a resizable window is tiled to fill its spot; the compositor decides that, not the engine.
