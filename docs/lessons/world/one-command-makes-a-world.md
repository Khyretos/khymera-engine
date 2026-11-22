---
id: world/one-command-makes-a-world
title: "One command makes a world: generators are bricks of one shape"
area: world
kind: technique
status: merged
date: 2026-11-15
tasks: [170]
tags: [procedural, generator, dungeon, wfc, city, seed, determinism, command, lua, editor]
what: Each procedural world (the town, the WFC dungeon) was code inside its own demo, started its own way with its own settings, so making a level meant hand-crafting it or re-explaining a generator every time.
why: Kees wants to send one command that runs a script instead of anyone (him or an AI) having to think up a level; the same seed must give the same world so a level can be shared as a line of text.
how: "kke/Gen.h: every generator is a parameter schema (name, type, range, default, tip; seed always), stages run in order, and one Layout out (grid of glyphs, graph of rooms and links, markers, kit placements, wall colliders, stats). Every random number comes from Context::rng(stage, salt), a seed tree hash(seed, stage, salt). One registry feeds ./kke gen (tools/gen), Lua gen.* (ScriptGen) and the coming World Blueprint view. Built in: dungeon (rooms + spanning tree + loops, entrance, boss = farthest room, intensity) and wfc (task 162's tiles); city wraps the crowd demo's buildTown."
purpose: "Any game that wants levels from a seed: write the generator once as a brick and it gets a command, a Lua call, an editor panel and a determinism test for free; share a level as its command."
kees: "it's easier to send just a command that executes a script instead of you needing to procedurally generate or think about these things"
source: Kees 2026-11-15 03:44 + 03:47 UTC; plan research/souls-dungeon-tools.md section 3
settings:
  - name: "--seed"
    default: "1 (dungeon), 162 (wfc), 11 (city)"
    range: 0 .. 2147483647
    does: which world; the same seed always gives the same bytes (the layout's fingerprint)
  - name: "--stage"
    default: "(every stage)"
    range: a stage name (./kke gen help NAME lists them)
    does: stops after that stage, to see how it builds (the editor's stage slider)
  - name: "--check"
    default: "off"
    range: flag
    does: makes the world 3 times, one on another thread, and fails unless all are identical
  - name: "dungeon --loops"
    default: 0.25
    range: 0 .. 1
    does: chance a room also joins a near room; 0 is a pure tree (one way through), 1 many ways round
proof: [tests/test_gen.cpp]
related: [world/each-technique-in-its-place, world/wfc-builds-from-kit-pieces, world/rules-per-kind-and-checks-that-reject]
---

## What happened

Kees asked for generator tools for the souls-like dungeon and the procedural worlds: one command or
script that makes a city, a dungeon or a level, so nobody has to hand-craft one. The town (task 156)
and the WFC dungeon (task 162) each lived in their own demo with their own settings and no way to run
them alone.

## The fix

`engine/include/kke/Gen.h` gives every generator the same shape: a schema, stages, one layout. The
schema is the only place a knob is described: the command line's flags and `--help`, Lua's table
and the editor's panel come from it, and a wrong value says what is allowed. `./kke gen dungeon
--seed 42` prints the map, the counts, its fingerprint and the command and Lua that make it again;
`--scene` writes a level file; `--check` proves it is deterministic. Generators register where their
code lives: the engine's in `registerBuiltins`, the town in `demos/crowd_demo/src/CityGen.cpp`.

Measured in the cloud: dungeon 0.2 ms (48 x 36 cells, 10 rooms), 2.2 ms at 160 x 160 with 80 rooms;
wfc 2.3 ms; city 60-80 ms for 5 x 5 blocks. Budget for a dungeon: 50 ms on a worker.

## How to check it

`./kke_tests --gtest_filter='Gen.*:ScriptGen.*'` (12 tests): the same bytes over 60 seeds and on
another thread, 300 dungeon seeds with every room reachable from the entrance and the boss in the
farthest room, a command that makes the same layout again. By hand: `./kke gen dungeon --seed 42
--check` prints `check: 3 runs ... gave the same ... bytes`.

## Lesson

Write a world generator once as a brick (schema in, stages, one layout out, every random number from
a seed tree per stage) and it gets a command, a Lua call, an editor panel and a determinism test for
free; then a level is just its command line.

## Soucouyant result (2026-11-15)

Merged with 170 (PC batch 20, HEAD 1ae813f2, 3041 pass): the same seed gives the same layout; a dungeon takes 0.92 ms. The city layout differs between the cloud and the PC because the PC reads the real Synty sizes.
