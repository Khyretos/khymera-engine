---
id: performance/a-step-the-main-thread-waits-for-may-take-the-free-core
title: "A step the main thread waits for may take the free core"
area: performance
kind: fix
status: queued
date: 2026-12-20
tasks: ["182"]
tags: [threads, governor, femfx, physics, windows]
what: "The governor keeps one core free for the rest of the game, but while FEMFX steps the main thread only waits (FmUpdateScene runs on it), so that core sat idle during the step."
why: "Row 182 bench on Windows (45d549a92, 182-bench-c.csv): 8 bodies all awake stepped in 25.8 ms with 2 workers, 16.2 ms with 3 (the round 1 governor) and 14.2 ms with 4; busiest block max 95.7, 52.2 and 37.3 ms."
how: "ResourceBudget::stepThreads = the worker share + 1, at most the usable cores, only with automatic threads; FEMFX's pool uses it. Between steps the pool threads sleep, so the core is free again. Setting performance.stepBorrowsCore (on), KHY_STEP_BORROW=0 to compare."
purpose: "The soft-body step gets the whole machine for the few milliseconds nothing else of the game runs, and gives the core back after."
proof: []
---

Row 182 round 2. Test `ResourceGovernor.AStepTheMainThreadWaitsForTakesTheFreeCore` (4 cores: 3 workers, 4 for a step; never more
than the cores, never more than one borrowed; the player's own count and the switch keep the share). Before/after: the Windows
`KHY_OPTION_LAB_BENCH=1` bench, femfx_step_ms in the awake phase, with `KHY_STEP_BORROW=0` and without.
