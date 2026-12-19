---
id: editor/the-view-cube-moves-off-the-games-hud
title: "A faint view cube still covered the game's HUD: it moves to a corner the HUD leaves clear"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G704]
tags: [editor, view-cube, hud, layout]
what: "The view cube was made faint (30%) away from the mouse, but on 49e3e11e1 it still lay over rollback_fight's Bot health bar and duel's Red card name. Faint over HUD is still over HUD."
why: "Windows list E, 19 Dec: G704 failed on 2 of 4 games."
how: "EditorModule::gameHudBoxes walks the game's shown UI pages every quarter second and keeps the boxes that draw (text, img, progress, fields, a background colour or decorator; not backdrops over half the view). editor::viewCubeCorner tries the corner the cube is in, then top right, top left, bottom right, bottom left; with HUD in all four the cube waits until the mouse comes near."
purpose: "Editor overlays in the game's view never sit on the game's own HUD: they step aside, they don't just fade."
proof: [engine/src/EditorView.cpp, engine/src/modules/EditorViewport.cpp, tests/test_editor_view.cpp]
source: "EDITOR G704, 19 Dec"
---

## How to check it

Open rollback_fight and duel in the editor (installed head build), mouse parked low in the scene view. The cube
sits in a corner with none of the game's bars, names or cards under it (duel: bottom right; rollback_fight: a top
corner the Bot bar doesn't reach). Test: EditorView.TheViewCubeGoesToACornerTheGamesHudLeavesClear.
