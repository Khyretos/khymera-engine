---
id: editor/players-move-the-hud-per-screen-shape
title: "Players move, size and hide HUD parts, one layout upright and one sideways"
area: editor
kind: technique
status: queued
date: 2026-12-07
tasks: [G394]
tags: [hud, ui, rmlui, phone, portrait, game-shell, layout]
what: "Every game can let players move, size and hide the parts of its HUD a page marks data-hud. Settings > Display > Edit HUD layout opens an editor over the frozen game. The layout is saved per player in hud_layout.json, one for wide screens and one for upright ones."
why: "Kees 7 Dec: most games want an editable HUD, and an upright phone must keep the HUD on the edges, off the main view. A per-game hard-coded layout cannot do that for every player and screen."
how: "khy/HudLayout.h keeps the placements (offset in short sides of the screen, scale, hidden) per shape. HudOverlay applies them as a CSS transform and visibility, restyling only on change, and draws the editor. On upright screens, parts dropped on the game's view band move to the nearer edge."
---
Switch on: game.json "hud": {"editable": true, "portraitView": [0.25, 0.75]}, the editor's The game > HUD, or Lua ui.hudEditable(true).
A marked part must not carry its own transform: the layout uses it. Hidden parts still run (a hidden score still counts).
Proof run: tennis with KHY_MAIN_MENU=hud (sideways, and KHY_WINDOW=720x1600 KHY_UI_PROFILE=phone upright).
