---
id: editor/undo-puts-back-the-values-not-the-frame
title: "Undo of the sun knob puts back the Inspector's values, not a frame"
area: editor
kind: fix
status: queued
date: 2026-12-20
tasks: [G932]
tags: [editor, undo, lights, sun]
what: "After dragging the sun's knob, Ctrl+Z brought Height back but left From at 197.16 deg instead of 135, and the sun's colour went from #FFF3E0 to #FEFFEB."
why: "Shadow-desktop proof of G932 on f6489df32, 20 Dec."
how: "The undo step set the frame from before the drag, which went through the angles again (sunAnglesOf, then From and Height one at a time) and whatever else follows the sun's height. It now keeps every editable Inspector value of the light from before the drag (EditorModule::propState) and puts them back exactly (putPropState, two passes, only the ones that differ); redo puts back the values after the drag."
purpose: "Ctrl+Z after any drag gives back exactly what was there."
proof: [engine/src/modules/EditorViewport.cpp]
source: "EDITOR, proof-failure fix 20 Dec"
---

## How to check it

proof-recipe.md "G932 r2 sun knob undo". Not run here.

## The lesson

An undo step keeps the values the person sees, not a value they are worked out from: a round trip through other maths is not exact, and other settings may follow it.
