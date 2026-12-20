---
id: performance/half-the-cores-starves-a-four-core-pc
title: "Half the cores starves a four-core PC"
area: performance
kind: fix
status: queued
date: 2026-12-20
tasks: ["182"]
tags: [threads, governor, femfx, physics, windows]
what: "The resource governor gave workers half the usable cores, so a 4-core i5-4590 ran FEMFX, Jolt and the model workers on 2 threads."
why: "Row 182 bench on Windows (45d549a92): 8 bodies all awake stepped in 25.8 ms with 2 workers and 14.2 ms with 4 (KHY_PHYSICS_THREADS=4); implicit 3.69 to 2.21 ms, solve 3.96 to 1.88 ms. Half of a small machine leaves the solver waiting while cores sit idle."
how: "khy::computeBudget: every core but one up to 4 cores (2 -> 1, 3 -> 2, 4 -> 3), half the cores from 5 on as before (phones and desktops of 8 and more keep their count). One core always stays free; performance.workerThreads and Use everything still win."
purpose: "A 4-core PC gets most of its cores for physics without taking the last one from the OS, voice chat or a browser."
proof: []
---

Row 182 (FEMFX bodies lab). Test `ResourceGovernor.LeavesRoomByDefault` (the small-machine counts, one core always free, never
fewer workers with more cores). Before/after: the same Windows `KHY_OPTION_LAB_BENCH=1` bench, femfx_step_ms in the awake phase.
