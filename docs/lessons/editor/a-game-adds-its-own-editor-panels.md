---
id: editor/a-game-adds-its-own-editor-panels
title: "A game adds its own editor panels from C++ or Lua; game-specific panels are opt-in"
area: editor
kind: direction
status: queued
date: 2026-12-19
tasks: [G497]
tags: [editor, panels, scripting, engine-first]
what: "Every panel lived in the engine's editor, so one game's tool (Weapon Styles) showed in every project and a new game tool meant an engine rebuild."
why: "LIST row G497, moved up for the engine-first editor generality (Kees 19 Dec)."
how: "khy/EditorPanels.h: EditorPanel base class + registerEditorPanel for a game's C++; editor.panel{settings=, buttons=} for Lua (tune rows, hook EditorPanel); game.json editorPanels ticks opt-in panels (Weapon Styles) in Game settings."
purpose: "The engine's editor stays general while each game brings the tools it needs, without a rebuild."
proof: [engine/include/khy/EditorPanels.h, engine/src/EditorPanels.cpp, engine/src/modules/EditorGamePanelsUi.cpp, tests/test_editor_panels.cpp]
source: "EDITOR, LIST rows 19 Dec"
---

## How to check it

proof-recipe.md "Game panels (G497)".
