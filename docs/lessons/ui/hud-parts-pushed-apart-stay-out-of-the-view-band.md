---
id: ui/hud-parts-pushed-apart-stay-out-of-the-view-band
title: "A HUD part pushed off another stays out of the game's view band"
area: ui
kind: fix
status: queued
date: 2026-12-15
tasks: [G498]
tags: [hud, layout editor, phone, portrait, view band]
what: "Windows proof on 97edafbf0 (KD 400 x 880 upright): the money card dropped on the work order turned red and slid clear, but it landed with its lower 26 px inside the blue band, the game's own view."
why: "HudOverlay::settle kept the box out of the band first (keepClear) and then pushed it off the other parts (keepApart), which knew nothing of the band, so the shortest push (down under the order) took it back in."
how: "In portrait, settle adds the band as one more box keepApart keeps off, when the box is clear of the band at that point; the card then goes beside the order instead. Test HudLayout.APartPushedOffAnotherStaysOutOfTheViewBand. [theory: not built]"
purpose: "Every rule the drop obeys is checked in the same search, so one rule cannot undo another."
proof: [engine/src/backends/rmlui/HudOverlay.cpp, tests/test_hud_layout.cpp]
source: "Windows proof G498-97edafbf0-lines.txt (PARTIAL)"
related: []
---

## How to check it

KD at 400 x 880 upright, HUD layout editor (KHY_MAIN_MENU=hud:8): drag Money and level onto Work order and let go.
It slides beside the order (to its left) and no part of it is inside the blue band.

## Lesson

When a placement has two rules, run them as one search over the same candidates; applying them one after the other
lets the second undo the first.
