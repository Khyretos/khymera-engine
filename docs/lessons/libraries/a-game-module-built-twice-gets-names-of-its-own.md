---
id: libraries/a-game-module-built-twice-gets-names-of-its-own
title: "Game C++ built into the game and into a hot library gets names of its own in the library"
area: libraries
kind: technique
status: queued
date: 2026-12-19
tasks: [rule]
tags: [hot-reload, game-code, linking, kreative-destruction]
what: "KD's carry and cart C++ now also builds as a hot library, so a change reloads while the game runs (the level restarts). The game keeps its own copy as the default, and the game exports its names for hot libraries. With the same names, the library's calls to its own functions could bind to the game's old copy, so a rebuilt library would still run the old code."
why: "Kees 19 Dec: a game's own C++ must change without rebuilding the engine."
how: "In the library the classes live in an inline namespace (starter::hot, KHY_KD_HOT_COPY in src/KdCode.h). The source still says starter::CarryModule, but the mangled names differ from the game's, so nothing binds across. One library holds both modules, because a module inside a hot library can't be found by its type: the carry gets the cart by pointer. KHY_KD_HOT=1 picks the library."
proof: [games/kreative_destruction/src/hot/KdGameplay.cpp, games/kreative_destruction/src/KdCode.h, games/kreative_destruction/CMakeLists.txt]
source: "EDITOR plan 19 Dec (editor level plan, part d2; the user picked: the level restarts)"
related: [libraries/hot-modules-hand-back-their-lua-functions]
---

## How to check it

Start KD with `KHY_KD_HOT=1` from a KHY_HOT_RELOAD build. The log loads `libkd_gameplay`. Change a carry tunable default in
CarryModule.h (for example `ahead`), run `cmake --build build --target kd_gameplay`, and the log says `reloaded ...` and
`KD code reloaded: the level starts again`. A picked-up piece then sits at the new distance.
