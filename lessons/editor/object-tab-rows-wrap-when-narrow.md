---
id: editor/object-tab-rows-wrap-when-narrow
title: "The Animation Studio's Object tab cut buttons and the Lua line off when docked narrow"
area: editor
kind: fix
status: queued
date: 2026-12-12
tasks: [G351, G157]
tags: [editor, animation-studio, layout, polish]
what: "Docked beside the scene (about 300 px), the Object tab cut the part's Top button to 3 px, ran each id row's Lua line past the edge, and squeezed an animation's pivot into three boxes too small to read."
why: "Those rows put every control on one line with sameLine, whatever width was left."
how: "Middle, Top, the Lua line and its Copy use ui::sameLineIfFits (a new line when they would not fit); an animation's Pivot takes the whole line with Ground under it when the column is narrow."
purpose: "Every control in a docked editor panel stays whole and clickable at any width."
---
Seen in the G157 proof shots (uitest proof_1206.py G157 at 1920x1080, n134): "Top" at x 1020-1023, "Lua: interact.motor(thing, \"w".
