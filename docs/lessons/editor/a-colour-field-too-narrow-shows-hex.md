---
id: editor/a-colour-field-too-narrow-shows-hex
title: "G601: the Inspector's Tint read \"1.0(\" in three cut boxes at 1100 px"
area: editor
kind: fix
status: queued
date: 2026-12-14
tasks: [G601]
tags: [editor, layout, narrow, colour]
what: "BUILD on 15ad44dee, 1100 px window: the Inspector column was so narrow that the Tint colour's three 0-1 boxes each showed \"1.0(\"; you could not read the colour."
why: "Colour fields always drew three number boxes in the room they had, however small."
how: "EditorInspector colour row: when a box can't hold \"0.00\" whole, the colour goes in one field. ui::colourEdit3/4 (fitColourFlags) show it as a hex code there, or the swatch alone (picker on click, numbers in its tooltip) when even hex doesn't fit. The chosen notation comes back when the column widens."
purpose: "Every colour in the editor reads whole at any panel width."
---
Proof: the G601 run at 1100x900, Player picked: Tint reads #FFFFFF (or a swatch), no cut boxes; at 1920 the three numbers are back.
