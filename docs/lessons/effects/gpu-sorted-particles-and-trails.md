---
id: effects/gpu-sorted-particles-and-trails
title: Trails, ribbons and sorting see-through particles on the GPU
area: effects
kind: technique
status: merged
date: 2026-11-01
tasks: [earlier]
tags: [particles, trails, sorting, gpu]
what: Particle trails and ribbons, with see-through particles sorted on the GPU.
why: Unsorted transparent particles look wrong.
how: See the body (tests/test_particle_library.cpp).
source: thread lesson file lessons/gpu-sorted-particles-and-trails.md
---

## The lesson as written by its thread

Tested 1 Nov 2026 on khymera-engine (claude/particle-trails): tests/test_particle_library.cpp,
tests/test_particle_sim.cpp, and a read-back check in khy_demo (KHY_PARTICLE_SORT_CHECK=1).

### Why sort at all
See-through things (smoke) blend over what is behind them, so they must be drawn far to near.
Light-adding things (sparks, glows) give the same picture in any order: never sort those.
Unsorted thick smoke shows rings and blotches where the storage order shows through.

### Bitonic sort in four lines
1. Pad the list to a power of two (n). Padding gets a key that sorts last.
2. For k = 2, 4, ... n: for j = k/2 down to 1: compare element i with i XOR j, and swap if
   out of order. The direction is "largest first" when (i AND k) == 0.
3. Steps with j < 512 touch only pairs inside a block of 512, so one workgroup does all of
   them in shared memory. Only the steps with j >= 512 need one dispatch each.
4. Put a memory barrier between dispatches. Nothing comes back to the CPU.

### Trails and ribbons
- A trail is the particle's own past: keep a few points (8 here), sampled every trail/8 seconds,
  and draw a strip through them that gets thinner and fainter toward the end.
- On the GPU no history is kept. If the motion has a closed form, evaluate it at earlier times.
  If the particle is stepped, draw a straight trail back along its velocity.
- A ribbon joins different particles of one stream, in birth order. Give each emitter and layer
  its own ribbon id, so two streams never get joined.
- Give each strip point a direction from its neighbours, so the pieces meet without a gap.

### How to test it
- Unit test the data (parse limits, trail history order and length) on the CPU.
- For the GPU sort, copy the result to a CPU-readable buffer, read it once that frame's
  fence has passed, and check: each key <= the one before, and each slot exactly once.
- Show a before/after picture (sort off vs on) for the look check.

From the thread lesson file lessons/gpu-sorted-particles-and-trails.md.
