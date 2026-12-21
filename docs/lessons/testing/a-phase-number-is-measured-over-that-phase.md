---
id: testing/a-phase-number-is-measured-over-that-phase
title: "A phase number is measured over that phase"
area: testing
kind: fix
status: queued
date: 2026-12-21
tasks: ["182"]
tags: [bench, timing, fixed-step]
what: "The bodies lab csv on soucouyant (149e44c85) repeated one femfx_step_ms over up to three phases in a row and read 0 for the first, so the row 182 borrow A/B looked noisy and a phase late."
why: "Each row read FEMFX's one-second average, which is wall-clock and published from render(). With KHY_FIXED_DT the game clock moves 16.67 ms a frame, but a fast machine draws faster than real time, so one wall second holds several 2-3 s phases and the value at a phase's end belongs to an earlier stretch."
how: "PhysicsModule::stepTally() keeps every step's count and time, never cleared. The lab reads it at each phase's start and end and divides the differences. The csv adds wall_frame_ms and femfx_steps."
purpose: "A bench row says what its own phase cost, on a slow or a fast machine."
proof: []
---

Row 182 follow-up. A Windows run slower than real time hid it (each second fell inside one phase).
Check: on soucouyant, `KHY_OPTION_LAB_BENCH=1 KHY_OPTION_LAB_CSV=perf.csv` gives 16 rows with no femfx_step_ms repeated in a row, femfx_steps = the phase's seconds times the fixed tick rate
(120/120/180/120 per count at 60 Hz: settle 2 s, idle 2 s, hit 3 s, awake 2 s), and wall_frame_ms under 16.67 there.
