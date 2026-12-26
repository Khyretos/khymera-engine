---
id: testing/wfc-prove-backtracking-with-a-trap
title: Prove backtracking with a tile set that traps plain WFC
area: testing
kind: method
status: merged
date: 2026-11-14
tasks: [162]
tags: [wfc, testing, backtracking]
what: A test must show that backtracking solves what plain Wave Function Collapse cannot, not only that it does no harm.
why: On easy tile sets plain WFC never gets stuck, so a test there passes with backtracking broken.
how: Search seeded random subsets of 3-colour edge (Wang) tiles for one where plain WFC fails most seeds; assert it fails there and backtracking solves every seed.
purpose: Testing any search with an undo (WFC, a solver, a planner) on a case where the undo is needed.
settings:
  - name: subset seed
    default: 33
    range: any khy::Rng seed
    does: Which 18% of the 81 Wang tiles are kept; 33 traps plain WFC on 40 of 40 seeds on 12 x 12.
proof: [tests/test_wfc.cpp]
---

## What happened

The first idea for the test (floor and wall tiles) never contradicts, so it
could not tell backtracking from no backtracking.

## The fix

A small search (scratch program): random subsets of the 81 three-colour edge
tiles, each run 40 times without and with backtracking on 12 x 12. Subset 33
(11 or so tiles): plain WFC failed 40 of 40, backtracking solved 40 of 40.
`Wfc.BacktrackingSolvesWhatPlainWfcCannot` uses it (20 seeds: plain fails at
least 15, backtracking none, and every result is checked tile by tile).

## How to check it

`./khy_tests --gtest_filter='Wfc.Backtracking*'`.

## Lesson

To test an undo, first find the case that needs it, and assert that the
version without it fails there.

## Soucouyant result (2026-11-15)

Merged at 87603da2 (GCC 16 strict, 2966 pass, 0 fail). Generation bench:
dungeon 0.76 ms median, town block 0.12 ms. Still open: a 0-2 fps hitch when
reseeding, and the dungeon overview is near black.
