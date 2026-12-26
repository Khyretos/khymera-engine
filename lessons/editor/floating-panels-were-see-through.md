---
id: editor/floating-panels-were-see-through
title: "A floating editor panel showed the text and game behind it"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G519, G484]
tags: [editor, theme, imgui, panels]
what: "The House kit panel, which opens floating, showed the Inspector's text and the game through it in every frame of HARD TASKS' G484 film; the red error note did the same."
why: "Every theme filled panels at 97% (the error note at 96%); the UI blends in linear light, where 3% of white text under a dark fill comes out as a readable grey. Docked panels hid it because only the dark gap is behind them."
how: "Panels are filled solid in every theme (as the menus already were, b55), the error note too; a theme test checks WindowBg alpha is 1. Only the controller hint over the scene stays see-through on purpose."
purpose: "Every editor panel can be read wherever it floats, over any panel or game."
---
Every undocked panel had the fault (House kit, any panel dragged out, the error note), not the House kit alone.
Proof: the House kit floating over the Inspector, same base (83c52ec1e + G484) before and after.
