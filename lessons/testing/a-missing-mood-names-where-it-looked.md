---
id: testing/a-missing-mood-names-where-it-looked
title: "Dungeon proof logged \"no mood called 'dungeon'\" with no clue where it looked"
area: testing
kind: fix
status: queued
date: 2026-12-14
tasks: ["178", G114]
tags: [proof, mood, dungeon, logging]
what: "BUILD on 18d740028: dungeon_demo logged \"no mood called 'dungeon'\" though demos/dungeon_demo/moods/dungeon.yaml exists since 13 Nov. The run's game folder (the parent of its scripts folder) had no moods/, so it was a scripts-only or stale copy, but the line didn't say which folder."
why: "loadMood's error listed the moods it could find, never the folders it searched, so a wrong game folder looked like a missing file."
how: "Mood.cpp loadMood: the error now says \"no mood called 'x' in <game>/moods, moods, assets/moods\". The missing mood is not why the rooms are black: the dungeon mood itself has no sun and no fill, so the default look is brighter; the black frames are the unlit lamps (KHY_OPTION_LIT)."
purpose: "A wrong game folder in a proof run shows in its first warning line."
---
Proof: the next dungeon_demo run that misses a mood prints the folders; a normal run logs "mood 'dungeon' (.../moods/dungeon.yaml)".
