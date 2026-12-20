---
id: editor/view-cube-tries-the-edge-middles
title: "The view cube tries the middles of the view's edges when the HUD takes every corner"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G704]
tags: [editor, view-cube, hud]
what: "character_creator in the editor showed no view cube at all: its HUD has buttons top left and bottom left and the Create your character panel down the right, so every corner was taken and the cube was left out (until the mouse came near the top right), with the left and bottom middles of the view clear."
why: "PC proof of G704 on f6489df32, 20 Dec (SEEN); rollback_fight, duel and platoon passed."
how: "viewCubeCorner tried only the four corners and gave -1 when each covered a HUD box. It now tries the edge middles after them (4 left, 5 bottom, 6 right, 7 top; kViewCubePlaces), and viewCubeBox places those. The kept place is still tried first, so the cube does not hop."
purpose: "The view cube is always reachable in the editor without covering the game's own HUD."
proof: [engine/src/EditorView.cpp, engine/include/khy/EditorView.h, tests/test_editor_view.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

EditorView.TheViewCubeGoesToACornerTheGamesHudLeavesClear passes (now with the every-corner and character_creator shapes). In the editor, character_creator: the cube shows faint at the left edge's middle (or the bottom's), clear of the buttons and the panel; hover: its Perspective and Views buttons; a click on the Y ball looks down. rollback_fight, duel and platoon as before. Not run here.

## The lesson

A placement that only knows four spots fails as soon as a layout fills all four: give it the next clear spots before giving up.
