---
id: editor/axis-letter-only-where-it-clears-the-number
title: "Narrow X/Y/Z fields drew the axis letter over the number's unit"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G601]
tags: [editor, fields, layout]
what: "In a narrow X/Y/Z field (the Object tab docked narrow) the faint X, Y or Z sat on top of the m of '-0.295 m'."
why: "The letter was drawn whenever the field was six letters wide, without looking at how wide the number was."
how: "gui::dragFloat3 measures the number as shown (centred) and draws the letter only where it clears it by 2 px; the coloured bar on the left always shows."
purpose: "Every three-number field keeps its axis colour and never hides part of its own value."
---
Proof: test EditorUi.TheAxisLetterStaysOffTheNumber draws the field at 80 px a number with '-0.295 m' (no letter) and wide (letter), and a 72 px '2.00' field (letter, as the Level panel's Size). The letter is the only thing drawn in its faint colour, so the test counts its vertices.
