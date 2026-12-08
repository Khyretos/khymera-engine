---
id: platforms/hud-editor-parts-kept-apart
title: "HUD layout editor: a part let go on another slides to a clear spot"
area: platforms
kind: fix
status: queued
date: 2026-12-09
tasks: [G498, G399]
tags: [hud-layout, editor, phone]
what: "KD n108: the HUD layout editor let a dragged part lie over another (the money note over the work order); nothing showed it."
why: "settle() after a drag only kept the part on the screen and off the upright view band; other parts were not looked at."
how: "HudLayout::keepApart finds the shortest move (one push off a part, or two) that leaves it 4 px clear of every shown part and on the screen; HudOverlay::settle applies it after the screen and band rules, and parts under the dragged one are outlined red while dragging."
purpose: "Players can move HUD parts freely, but never end with one hidden under another."
---
Proof: KD at 400x880 on n130, KHY_MAIN_MENU=hud:10, a tape drags Skill points onto Money and level and lets go:
before it stays on top; after, Money and level turns red during the drag and Skill points lands just under it.
Tests: tests/test_hud_layout.cpp APartLetGoOnAnotherSlidesToTheNearestClearSpot.
