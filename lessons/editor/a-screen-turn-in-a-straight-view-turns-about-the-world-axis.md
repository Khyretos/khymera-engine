---
id: editor/a-screen-turn-in-a-straight-view-turns-about-the-world-axis
title: "A screen-ring turn in a straight-down view turns about up exactly"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G901]
tags: [editor, gizmo, rotate, top-view]
what: "A 90 degree step on the white Screen ring in the Flat top view saved pitch -1.0, yaw 89.98, roll 1.0 on a sidewalk and a lamp: the piece leaned about 1.4 degrees, too little to see but saved."
why: "Shadow desktop on cbeb2c006, 20 Dec (SEEN G901-a)."
how: "The screen ring turns about the line of sight, and the Flat top view looks about a degree off straight down (the fly camera never looks exactly down). editor::squareScreenTurn (EditorView.h) takes each drag step's turn: when its axis is within 2.5 degrees of a world axis and is not one of the piece's own ring axes, the same angle is made about that world axis exactly. Place and scale are kept. Test EditorView.AScreenRingTurnNearlyAboutUpIsAboutUpExactly."
purpose: "A turn the user means about up is saved as a pure turn about up."
proof: [engine/src/EditorView.cpp, engine/src/modules/EditorViewport.cpp, tests/test_editor_view.cpp]
source: "EDITOR, proof-run finding 20 Dec"
---

## How to check it

KD scratch copy, Flat top view: pick a sidewalk tile, Rotate, and turn it 90 degrees on the white Screen ring with snap on. PASS: the Inspector shows Rotation 0.00, 90.00, 0.00 and the saved entry has no pitch or roll. A coloured ring at an angle turns as before. Not run here.

## The lesson

A view that looks "straight" is often a degree off: a turn made about the line of sight must be squared to the world axis it is meant for.
