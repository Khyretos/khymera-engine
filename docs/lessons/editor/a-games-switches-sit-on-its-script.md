---
id: editor/a-games-switches-sit-on-its-script
title: "A game's own switch sits on its script's Inspector page, not in the engine's bars"
area: editor
kind: direction
status: queued
date: 2026-11-28
tasks: [G140]
tags: [inspector, tune, see-through, script, settings, chaos-buddies]
what: "Kees (voice note 5): the see-through was an engine setting on the Camera page, though it is Chaos Buddies' own feature; he wants to click the script and tick its booleans in the Inspector."
why: "The engine's panels are for the engine. A feature one game made belongs to that game, where its maker looks for it, and a clean game shows none of it."
how: "tune.flag and tune.number now record the script that declared them; the Script row's Inspector lists them under Settings as tick boxes and sliders (the same tuning.json values as the game's own page). arena.lua declares \"See-through walls\" and follows it every frame. The Camera page's See through layer list is gone. [theory] until a PC look."
purpose: "Any game feature with an on/off or a number: declare it in the script that owns it with tune.flag / tune.number, never as an engine setting."
proof: [tests/test_tune_script.cpp, engine/src/modules/EditorWatchUi.cpp, games/chaos_buddies/scripts/arena.lua]
source: "Voice notes 2026-11-28 note 5, TASKS G140"
related: []
---

## How to check it

Open Chaos Buddies in the editor, pick `arena.lua` in the scene tree: its Inspector shows Settings > See-through walls.
Untick it: walking behind a wall no longer cuts it open. The Camera page has no See through section.

## Lesson

Put a switch where its owner is. A game's feature exposed as an engine setting makes every other game carry it and
hides it from the person looking at the game's own code.
