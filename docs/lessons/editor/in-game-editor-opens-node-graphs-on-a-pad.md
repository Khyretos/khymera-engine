---
id: editor/in-game-editor-opens-node-graphs-on-a-pad
title: "The in-game editor could not show the game's node graphs or be used with a pad"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [230]
tags: [editor, in-game, nodes, gamepad]
what: "The in-game code editor (task 230) listed only .lua scripts: a player could not read or change the game's node graphs from inside the game, and pointing at a graph's blocks needed a mouse."
why: "Its first version left nodes out; the sandbox's GraphEditor already worked on a pad, but only through the sandbox's own pointer code."
how: "The list adds graphs/*.graph.json under Node graphs; A opens one in khy::ui::GraphEditor, recompiled on every change so problems show on the blocks. khy/PadPointer.h moves the real mouse from the left stick and A injects its button; right stick pans, triggers zoom, Y fits, X saves (temp file + rename), B goes back."
purpose: "A player with only a controller can read and change what the game's node graphs do, inside the game."
---
Proof: tests PadPointer.* (2) and InGameCode.ANodeGraphOpensSavesAndGoesBackOnAPad, plus starter-game shots of a graph opened from the list and moved with a recorded pad tape.
