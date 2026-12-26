---
id: platforms/hud-editor-band-text-off-game-cards
title: "Phone n109: the HUD editor's band label lay over a game card"
area: platforms
kind: fix
status: queued
date: 2026-12-08
tasks: [G415]
tags: [android, hud-layout, phone]
what: "Phone n109: the HUD layout editor's line 'The game's view: the HUD keeps to the edges' sat on KD's contractor card, and its help said 'the wheel sizes it'."
why: "The label was drawn at the bottom of the view band, where games put cards; the help was written for a mouse."
how: "The band's meaning moved into the editor's own bar (HudOverlay.cpp) as a second line when upright; the help names Bigger and Smaller first."
purpose: "Editor overlays put their words in their own bar, never free over the game."
---
Proof: KD at 400x880, KHY_MAIN_MENU=hud:10, frame 700, before and after on n111: the blue line across the card is gone
and the bar carries it.
