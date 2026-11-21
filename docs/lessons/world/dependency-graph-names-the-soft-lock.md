---
id: world/dependency-graph-names-the-soft-lock
title: "Check the dependency graph before it ships; name the soft lock in plain words"
area: world
kind: technique
status: merged
date: 2026-11-16
tasks: [211]
tags: [dependency-graph, puzzle, dungeon, softlock, keys, locks, used-up, co-op, players, acts, dominators, critical-path, validation]
what: "Rule books (195) check a generated grid, not the puzzle side: which goals, keys, locks, puzzles, fights and rooms need which. A small key used up on the wrong door, a key behind its own door or a co-op button the goal needs went unnoticed."
why: "Kees: a generated dungeon is only made when its puzzle graph complies with the game process (a start, an end, no way to soft lock yourself); conditions like slay N enemies, a weighted button or the key from room X; co-op may add, never be required; parameters (players, difficulty, rooms) tune it. The layered generator (210) needs one validator it can run on every layout."
how: "kke/DepGraph.h (kke::dep): nodes (start, goal, task, puzzle, item, key, lock, area, event, beat, and, or, slay, button) and edges that always point from what comes first (needs, uses = needs and uses up, unlocks, leads-to = walking, two-way unless oneWay). check(): Kahn's sort for need loops (walking loops are fine), a reachability fixpoint (all/any per node, any way in), dead nodes (never reached / helps nothing unless optional), key-behind-lock (reach with the lock banned vs forced open), used-up items (can `count` other users use it before something that still needs it, in an order the player may pick? then name that order), co-op required (reach with 1 player), then layers and the critical path (Knuth's and/or Dijkstra), dominators of the goal (Cooper-Harvey-Kennedy) as choke points that cut acts, a diamond score per act and sub-plot coupling. toDot() draws it; ./kke dep check FILE prints it and writes FILE.dot; Lua dep.check/dot/json/kinds."
purpose: "Any game with progression: a generated dungeon (210 builds a graph per layout and keeps it only when ok), a hand-made level (215 extracts one), the node editor's live red/green check (214) and the kids' mode of 209 (refuse to save a game that can't be finished, and say why)."
kees: "if it complies with the game process, as in start, end, and no way to soft lock yourself, then the dungeon is made ... co-op should not be something that is required for a puzzle to be solved"
source: Kees 2026-11-15 18:40 UTC (project chat); research/puzzle-dependency-graphs.md sections 3 and 5 (Weinberg GDC 2016, Gilbert 2014, The Dreams of Gerontius 2019, Fonseca, Dormans 2010)
settings:
  - name: "players (graph field, --players, dep.check opts)"
    default: 1
    range: 1 .. 8
    does: "how many people play; nodes with a higher minPlayers can't be done. The goal must also be reachable by one player (coop-required otherwise)"
  - name: "count / refill (item and key nodes)"
    default: "1 / false"
    range: "0 .. any / true, false"
    does: "copies of an item that gets used up; refill means it comes back (a bomb flower), so it never soft locks"
  - name: "need (node)"
    default: all
    range: all | any
    does: "all = every need first (an and-join); any = one is enough (an or node)"
  - name: "diamond score bands"
    default: "1 for 2-4 wide, 0.6 for 5-6, 0.2 wider, 0 for 1"
    range: fixed
    does: "per layer inside an act; 'linear' warns at 4+ single steps in a row, 'too-wide' above 6 things at once"
proof: [tests/test_depgraph.cpp, tools/dep/samples/dungeon-good.json, tools/dep/samples/dungeon-broken.json]
related: [world/every-dungeon-can-be-finished, world/one-command-makes-a-world]
---

## What happened

Task 211, the base for 210 and 212-216. The rule books of 195 walk the cells of a generated map,
but a game's progression (fight the skeletons for the small key, push the block on the plate to
open the water gate for the lantern, the crypt is too dark without it) had no model, so nothing
could say "this key is used up on the wrong door" before a player found out.

## The fix

`engine/include/kke/DepGraph.h`, `engine/src/DepGraph.cpp`, `engine/src/ScriptDep.cpp` (Lua
`dep.*`, bound next to `rulebook.*`), `tools/dep` (`kke_dep`, `./kke dep`), samples in
`tools/dep/samples/` (copied to `bin/samples/`). The broken sample has one small key and two doors
that use it up; the check says: "Soft lock: if you use the only 'Small key' on 'Bone gate' first,
you can't open 'Iron door' any more, and the goal needs it. The goal needs all of them and there is
only one, so every order gets stuck." and suggests count 2, a refill or a door that keeps the key.

The way back of a two-way walk is another way in, never a requirement: otherwise a door that opens
onto a room would need that room first and the fixpoint deadlocks (found while writing the sample).
A need loop off to the side (nothing the goal needs) is a warning, not an error.

## How to check it

`./kke tests --gtest_filter='DepGraph.*'` (18 tests). By hand:
`./kke dep check samples/dungeon-good.json` (OK, 2 acts, act 1 a diamond) and
`./kke dep check samples/dungeon-broken.json` (exit 1, the soft lock above), then
`dot -Tsvg samples/dungeon-broken.dot -o broken.svg` for the picture (red nodes are the soft lock).

## Lesson

Check progression as a graph, separately from the space it sits in (Dormans): optimistic
reachability first (cheap, monotonic), then only the things that get used up need order checks.
Name the order that gets stuck and the fix, in the maker's words, never just "unsolvable".
Co-op steps are checked twice: with the players who play, and alone.
