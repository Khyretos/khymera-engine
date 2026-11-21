---
id: world/markers-in-metres-before-dress
title: Markers made before the dress stage need the layout's cell size
area: world
kind: fix
status: queued
date: 2026-11-16
tasks: [210]
tags: [generator, layout, markers, metres, dungeon]
what: Doorway and rule-book markers made before the dress stage sat a quarter of the way to the middle (cell size 1 instead of 4 m).
why: A game places doors, keys and foes from the markers; at the wrong scale they float in rock or bunch up in the middle of the map.
how: placeRooms and wfcSolve set the layout's cell size from the theme first, so every later stage's cellPos is in metres.
purpose: Every marker a generator makes is in metres, whatever stage made it.
settings:
  - name: theme cell
    default: 4
    range: 2 to 6 m (theme none 4)
    does: The metres a grid cell is; set on the layout by the first stage that makes cells.
proof: [tests/test_dungeon_rules.cpp]
---

## What happened

The rule book's new stages (mission, puzzles) run before `dress`, which was the first place the
layout's `cell` was set. Until then it was 1, so `Layout::cellPos` gave positions a quarter of the real
ones: on seed 42 the doorway markers of a 48 x 36 map all sat inside a 12 x 9 m patch in the middle.

## The fix

`engine/src/GenDungeon.cpp`: `placeRooms` and `wfcSolve` set `l.cell = themeOf(p).cell` when they make
the grid, so every stage after them works in metres. `dress` sets the same value again. The same
stage order dropped the rule book's letters from the legend (`dress` set it afresh): it now puts its
own letters first and keeps what the puzzles stage added (`TheLegendNamesTheRuleBooksLetters`).

## How to check it

`DungeonRules.MarkersAreInMetres` (tests/test_dungeon_rules.cpp): every marker's cell (pos / cell)
lands on an open cell of the map. It failed before (markers bunched near the middle) and passes now.

## Lesson

Set a layout's scale where its grid is made, not where it is dressed: any stage may place things.
