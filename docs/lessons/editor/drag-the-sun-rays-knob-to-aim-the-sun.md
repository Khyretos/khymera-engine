---
id: editor/drag-the-sun-rays-knob-to-aim-the-sun
title: "Drag the sun ray's knob in the view to aim the sun"
area: editor
kind: fix
status: queued
date: 2026-12-19
tasks: [G932]
tags: [editor, lighting, gizmo, usability]
what: "The picked sun showed rings and a line the way its light goes, but the line itself could not be grabbed: aiming meant turning rings or typing angles."
why: "LIST row G932; tester usability log 19 Dec row 40."
how: "A knob at the line's sun end. Dragging it puts the end where the mouse ray meets a 1.5 m sphere round the handle (editor::sunTravelsFromGrab), sets the light through the gizmo's own setter and pushes one undo step on release."
purpose: "You aim the sun by pointing where the light should come from."
proof: [engine/src/EditorView.cpp, engine/src/modules/EditorViewport.cpp, tests/test_editor_view.cpp]
source: "EDITOR, LIST rows 19 Dec"
---

## How to check it

proof-recipe.md "Sun ray knob (G932)".
