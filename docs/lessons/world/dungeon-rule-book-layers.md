---
id: world/dungeon-rule-book-layers
title: Generate a dungeon in layers and keep it only when the dep graph passes
area: world
kind: technique
status: merged
date: 2026-11-16
tasks: [210]
tags: [dungeon, generator, tiers, sections, dependency graph, soft lock]
what: A dungeon of a chosen size (easy 3-5 rooms to epic 20) with sections, forks that meet again and no bare dead ends, that can always be finished.
why: A generated dungeon that soft-locks, or whose side ways lead nowhere, breaks the game; one that ignores its tier feels random.
how: Stages in order (rooms, graph, mission, corridors, rules, puzzles, dress, spawns, check); the last builds a kke::dep graph from the real cells and rejects the layout (next seed) on any failure.
purpose: Tiered, finishable dungeons from one command; the same checks for any grid generator.
settings:
  - name: tier
    default: custom
    range: custom, easy, medium, hard, epic
    does: Rooms, sections, forks, cracked walls, foes and floors from a table (kke/DungeonRules.h tiers()).
  - name: players
    default: 1
    range: 1 to 8
    does: More rooms (x 1 + 0.35 per extra player) and foes; adds an optional co-op chest.
  - name: hidden
    default: 0.5
    range: 0 to 1
    does: The share of dead ends that get a hidden wall with treasure instead of a chest.
  - name: rusty
    default: 0.3
    range: 0 to 1
    does: The share of side doors that are rusty (bash them open).
proof: [tests/test_dungeon_rules.cpp, showcase/3d-gameplay/task210/]
---

## What happened

Kees (2026-11-15) wanted dungeons made in layers, checked by the dependency graph, with tiers, sections
(key, slay, torches, button, lure, boss), paths that split and meet again, co-op never required, and
no dead end without a reason.

## The fix

`engine/src/DungeonRules.cpp`: the mission stage picks forks on loop links (both halves of the seal
lie one on each way; the boss door needs both); the puzzles stage puts the tier's sections on choke
rooms in order (bars until done), turns leftover sections into bonus rooms with a prize chest, fills
every dead end; the spawns stage places foes by the sections; the check stage builds the dep graph
(areas between gates, keys, halves, bombs, conditions, locks) and the rules no-bare-dead-end,
sections-in-order, boss-sealed, sections-on-the-way and tier-size. Any failure: `reject()`.

## How to check it

`./kke gen dungeon --tier epic --seeds 100` prints one line a seed and "100 of 100 seeds passed every
layer". `DungeonRules.AKeyTakenAwayIsCaught` removes a key and expects NOT OK.

## Lesson

Generate in layers, check the result as a player would need it (a dependency graph from the real map),
and throw away what fails: cheaper than a generator that tries to be right first time.
