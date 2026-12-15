---
id: editor/scene-view-marks-step-back-from-the-games-hud
title: "The scene view's cube and key hints step back until the mouse comes near"
area: editor
kind: fix
status: queued
date: 2026-12-15
tasks: [G704, G705]
tags: [editor, scene view, view cube, hints, hud, overlay]
what: "Row 158 audit: the orientation cube with its Perspective / Views buttons covered games' top-right HUD (Character Creator tabs, rollback_fight's bot health bar, platoon, duel), and the fly-camera hint bar covered their bottom-centre hints."
why: "Both were drawn at full strength all the time over the game's own picture, in the corners games use for their HUD."
how: "The cube draws at 30% and leaves out the two buttons (unless on) while the mouse is more than about 6 lines from it; the hint bar shrinks to its camera mark unless the camera is flying or free, or the mouse is in the view's bottom 4 lines. [theory: not built]"
purpose: "Editor marks over a running game stay out of the game's way until asked for."
proof: [engine/src/modules/EditorViewport.cpp]
source: "row 158 audit partial on 2267162eb/b10a04365, faults 2 and 3"
related: []
---

## How to check it

rollback_fight and sandbox in the editor, mouse over the Inspector: the bot health bar and the bottom hints read clear,
the cube is faint and the hint is a camera mark. Move the mouse to the top-right corner of the view: the cube and its
buttons come back; to the bottom: the key hints come back.

## Lesson

An overlay on someone else's picture shows itself in full only where the user is looking for it.
