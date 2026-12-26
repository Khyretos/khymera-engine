---
id: editor/khy-editor-code-paths-are-the-games
title: "KHY_EDITOR_CODE takes paths in the game's folder"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: ["62"]
tags: [editor, code-tab, start-hooks]
what: "KHY_EDITOR_CODE=scripts/game.lua, as the row 62 recipe writes it, did not open game.lua at start."
why: "Shadow-desktop proof of row 62 on c53eef97d, 20 Dec (SEEN)."
how: "The path went to openCode as it was, read from the working folder: an editor the launcher starts runs in the program's own folder, so scripts/game.lua was not there. A relative path is now tried in the open game's folder first (ScriptModule::projectFolder, else currentProjectFolder), and as given when it is not there."
purpose: "A recipe's start hooks work the same however the editor was started."
proof: [engine/src/modules/EditorModule.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

Start the editor on a starter game copy with KHY_EDITOR=1 KHY_EDITOR_CODE=scripts/game.lua, from the launcher and straight: the Code tab opens with game.lua in both. An absolute path still opens. Not run here.

## The lesson

A path a person or a recipe types is relative to the game they think in, not to the program's working folder.
