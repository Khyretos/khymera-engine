---
id: lighting/shadow-rays-without-rt-hardware
title: Shadow rays without ray-tracing hardware
area: lighting
kind: technique
status: merged
date: 2026-11-01
tasks: [F86]
tags: [ray tracing, bvh, cwbvh, shadows]
what: Software ray-traced sun shadows on a GPU with no ray query.
why: Ray-traced looks on older GPUs.
how: A compressed wide BVH traversed in a compute shader; see the body.
source: thread lesson file lessons/software-ray-tracing-cwbvh.md
---

## The lesson as written by its thread

Goal: answer "is anything between this point and the sun" on a GPU with no ray query.

1. Do not write your own BVH builder. tinybvh (MIT, header only) builds a CWBVH: 8-wide nodes, 80 bytes each, triangles stored pre-transformed. Copy its traversal kernel to GLSL.
2. Write a CPU twin of every shader loop and test it against brute force (check every triangle). Disagreements should be 0. Add axis-aligned rays: 1/0 must be ±1e30, not inf, or the box test gives NaN.
3. Moving or skinned meshes: do not rebuild every frame. Build a binary BVH once, sort its nodes by depth, and refit the boxes on the GPU one depth level per dispatch, deepest first, with a barrier between levels.
4. A TLAS is not needed for sun shadows. Use a grid in the sun's view: each cell lists the instances whose box crosses it, plus a short "everywhere" list for huge things like the ground.
5. Test on the GPU against brute force too (4000 random points), including a moved skinned mesh.
6. Pitfall: when you add a "force software" switch, check that every caller still gets what it means. The ray query self-test silently became a software scene and failed.
7. Pitfall: CPU-only Vulkan (lavapipe) may select a low-end hardware profile with shadows off, so no screenshot shows shadows. Force the profile (KKE_TARGET=desktop).
8. Timing: use GPU timestamp queries, and report on a time window (every 2 s), not every N frames. Slow machines never reach N frames before the mode changes.

From the thread lesson file lessons/software-ray-tracing-cwbvh.md.
