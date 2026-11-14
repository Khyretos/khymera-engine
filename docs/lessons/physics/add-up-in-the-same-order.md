---
id: physics/add-up-in-the-same-order
title: Add up in the same order (GPU determinism)
area: physics
kind: technique
status: merged
date: 2026-11-09
tasks: [PF2]
tags: [gpu, determinism, floats, water]
what: Thousands of GPU threads adding floats into one grid gave different results each run.
why: Float addition is not associative.
how: Fixed-order sums; see the body.
source: thread lesson file perf/pf2/lesson.md
---

## The lesson as written by its thread

**The idea.** On a GPU, thousands of threads add into the same grid. If each thread adds its float straight into the grid, the order of the adds changes from run to run, and float addition is not associative: (a + b) + c can differ from a + (b + c) in the last bit. The water would then never be exactly the same twice.

Our water turns every share into a whole number first (fixed point: multiply by 2^19 and round). Whole numbers add up the same in any order. That is what made today's speed-up safe: we changed *where* the adds happen (first in shared memory, then once to the grid) and *in which order* (sorted by block), and the grid still gets exactly the same numbers.

**Tested.** On the cloud's software GPU, the dam break was run twice, with the old pass (`KKE_MPM_GPU_SORT=0`) and the new one. A fingerprint (hash) of all 25,872 particle positions was the same at step 300 (`305e67de`) and step 600 (`68e5bd39`) in both runs, and the same again for the ice scene.

**Try it yourself.** In Python: `0.1 + 0.2 + 0.3 == 0.3 + 0.2 + 0.1` is `False`, but `1 + 2 + 3 == 3 + 2 + 1` is `True`. Scale by 10, add as integers, divide at the end, and the order stops mattering.

**A second, smaller lesson.** Not every "faster" idea is faster. Walking the CPU's particles in block order sounded like better cache use, but the benchmark said 25-29 ms before and 30-33 ms after (the grid already fit in the cache), so it was dropped. Measure, then keep.

From the thread lesson file perf/pf2/lesson.md.
