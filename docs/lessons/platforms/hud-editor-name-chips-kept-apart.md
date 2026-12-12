---
id: platforms/hud-editor-name-chips-kept-apart
title: "HUD layout editor: the names of two parts side by side lay over each other"
area: platforms
kind: fix
status: queued
date: 2026-12-12
tasks: [G504, G498]
tags: [hud-layout, editor, phone]
what: "KD at 400x880 (G498 proof, n130): the 'Skill points' name chip sat over the 'Money and level' part just above it, and two names could touch."
why: "Every name was drawn 20 dp above its own box by CSS (under it only at the screen's top); nothing looked at the other names or parts."
how: "HudLayout::placeChips picks each chip's spot in order (above-left, below-left, above-right, below-right, inside) the first whole on the screen and clear of the chips placed before it and of the other parts; HudOverlay::drawEditor measures each chip as drawn last frame and sets it there."
purpose: "Every part's name in the HUD editor can be read, however close the parts are."
---
Test HudLayout.NameChipsOfPartsSideBySideDoNotTouch. Proof: KD at 400x880 with the HUD editor open (KHY_MAIN_MENU=hud:10) and Skill points
dragged under Money: before the chips touch, after they are apart.
