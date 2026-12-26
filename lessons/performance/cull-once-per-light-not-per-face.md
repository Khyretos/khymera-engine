---
id: performance/cull-once-per-light-not-per-face
title: A point light's shadow faces cull a short list gathered once per light
area: performance
kind: fix
status: merged
date: 2026-11-14
tasks: [148c]
tags: [shadows, point lights, cpu, culling, vsync, p95, night, town, prepass, frame pacing]
what: "The living town's night street missed 60 fps (p95 19.4 ms) although its GPU took only 13.9 ms: recording the shadow passes took 10 ms of CPU. Each of the 24 point-shadow faces (4 lamps or shops x 6) walked all ~53,000 copies of the town and tested each box against its frustum."
why: "A frame is as slow as its slowest side. With vsync, a CPU frame over 16.7 ms misses the slot even when the GPU is idle half the time, and the p95 shows it; the GPU numbers alone said everything was fine."
how: "ModelModule gathers, once per light and frame, the copies whose box meets the light's reach (a cube of shadowRange round it); each face culls only that list and batches it the same way as before (draw group and level, two or more to an instanced draw). Cloud: Models.renderShadow 9.93 -> 1.05 ms a frame, picture identical bit for bit. Also: pbr_common.glsl skips a key light's shadow taps where the surface faces away (its share is exactly 0): identical picture, main pass about 11% cheaper on lavapipe."
purpose: "Any work repeated per face, per cascade or per view should first cut the world down once to what that light or view can reach. Before tuning the GPU, check whether the frame is CPU-bound: run uncapped (KHY_BENCHMARK) and compare record time with GPU time."
source: "PC sweep 2026-11-14 (perf/task148c/sweep/): MSAA off -4 ms GPU and VRS -2.6 ms GPU left the p95 at 19.5 ms; uncapped run showed record 14.7 ms, renderShadow 10.05 ms."
settings:
  - name: KHY_POINT_SHADOW_CULL
    default: 1
    range: 0 or 1
    does: 0 = every face walks every copy (the old way, to measure)
  - name: KHY_DEPTH_PREPASS
    default: 0
    range: 0 or 1
    does: 1 = the GPU-culled copies' depth first, then shading without depth writes (task 148c; off until a real GPU measures it faster; 5x slower on lavapipe)
  - name: crowd_demo Look and cost panel
    does: the Depth prepass (town) and Lamp shadows nearby copies only switches
proof: [showcase/performance/task148c/]
related: [performance/rank-against-the-budget, performance/the-cheapest-work-is-unneeded-work, performance/a-setter-with-the-same-value-costs-nothing]
---

## Lesson 148c (cloud-tested; PC numbers in perf/task148c/)

The ticket said "GPU 13.8 ms, over budget", and the first sweep turned GPU features off one by one: MSAA
off took 4 ms off the GPU and the p95 did not move. That was the answer: the bench is vsync-locked, so a
frame over 16.7 ms on either side misses its slot, and the slow side was the CPU. An uncapped run then
showed 10 ms of 14.7 ms record time in shadow recording. Measure both sides before choosing what to make
cheaper; a feature sweep that leaves the p95 alone points at the other side.

## Soucouyant result (2026-11-15)

Merged at 0decbd5c: the CPU cost on the night street is fixed, but a GPU
stall with hitches appeared; task 148c continues on it.
