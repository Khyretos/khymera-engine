---
id: performance/rank-against-the-budget
title: Rank against the budget, not against each other
area: performance
kind: method
status: merged
date: 2026-11-09
tasks: [PF1]
tags: [profiling, budget, 16.7 ms]
what: Systems ranked by share of the frame point at the wrong work.
why: What matters is what breaks 16.7 ms.
how: A system costs max(CPU ms, GPU ms) in the demo where it hurts most; rank by that.
source: thread lesson file perf/lesson-PF1.md
---

## The lesson as written by its thread

**Idea.** A frame has 16.7 ms at 60 fps. The CPU builds frame N+1 while the GPU draws frame N, so a frame costs roughly the larger of the two, not their sum. A system costs `max(CPU ms, GPU ms)` in the demo where it hurts most. Rank by that number as a share of 16.7 ms.

**Why KKE_FIXED_DT=60 for profiling.** An uncapped demo at 500 fps only runs a 60 Hz physics step every ~8th frame, so "physics 0.3 ms a frame" hides a 2.4 ms step. With a fixed 1/60 s per frame, every frame does one 60 Hz step, so each frame's work is what it costs at 60 fps.

**Try it (tested in the cloud, lavapipe):**
```bash
benchmarks/profile.sh build/bin /tmp/prof starter_game two_d_demo
python3 benchmarks/rank_systems.py /tmp/prof
```
On a software GPU the top line is `gpu: post and overlay` at ~160 ms (966% of the budget). The FSR upscale and tone map run on the CPU there. That shows why the numbers that count have to come from the real GPU on soucouyant: lavapipe only checks that the plumbing works.

**Check yourself.** Why is "post and overlay" bigger than the sum of the passes inside it? (GPU zones nest: it holds the overlay modules and the developer UI.)

From the thread lesson file perf/lesson-PF1.md.
