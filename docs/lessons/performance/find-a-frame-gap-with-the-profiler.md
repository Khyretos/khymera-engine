---
id: performance/find-a-frame-gap-with-the-profiler
title: Find a frame-time gap with the profiler, not by guessing
area: performance
kind: method
status: merged
date: 2026-11-01
tasks: [earlier]
tags: [profiling, tracy, shadows, frame time]
what: Ray-traced shadows ran 25 fps slower, yet the shadow pass took 0.1-0.2 ms.
why: The guess pointed at the wrong pass.
how: CPU zones round every step; see the body.
source: thread lesson file living-sky/LESSON.md
---

## The lesson as written by its thread

Context: khymera-engine, 1 Nov 2026. With ray-traced shadows on, the natural_light comparison ran about
25 fps slower than probes. Yet the shadow pass itself took only 0.1-0.2 ms.

### The method (tested)

1. Put CPU zones round every step of the suspect code: `KHY_PROFILE_SCOPE("name")`. Put a GPU zone
   round its command recording: `Renderer::GpuZone`. Put a named zone on every place that can wait
   for the GPU, such as `vkDeviceWaitIdle`, a one-off submit, or a readback.
2. Capture with `KHY_PROFILE=file.json:300`. Read the zones in steady state only (skip the first 60
   frames: loading is different). A short Python script over `traceEvents` is enough; use medians,
   not averages.
3. Tag each wait site with its own name, such as its line number, to find which one fires.
   Then add a temporary log at that site to find which object triggers it.
4. When a zone has no children but is still slow, add counters for what it walks
   (`Profiler::counter`). Those counts tell you whether it is "many items" or "a slow call".

### What it found, in order

- A mesh that changed its triangle count every frame rebuilt its ray data with three full GPU waits.
  Fix: build the ray geometry over the buffer's capacity, with spare triangles as index 0 three
  times, then refit it.
- Many meshes re-uploaded identical data every frame. Fix: compare before bumping the version.
- Every hardware refit was recorded on its own. Fix: one batched `vkCmdBuildAccelerationStructuresKHR`.
- The spare triangles all sat at one point, which made one BVH leaf of thousands of triangles, refitted
  by a single GPU thread (3.4 ms). Fix: spread them over the tree at build time and skip them in the
  refit.
- 1403 rigid parts each made 2 driver calls a frame (0.68 ms). Fix: cache the material once.

Final result on the RX 9070 XT:
- GPU waits: 0.
- CPU ray-scene build: 0.12 ms.
- Software GPU build: 3.45 ms → 0.09 ms.

### Rules to keep

- Never wait for the GPU in a frame: retire old resources and free them N frames later.
- A test scene that is too small hides per-item costs. Check the counts on the real scene.
- Spare capacity in a BVH must not pile up in one place.

From the thread lesson file living-sky/LESSON.md.
