---
id: performance/gpu-occlusion-edge-clamp
title: Clamp a depth-pyramid fetch with sizes you computed, not textureSize()
area: performance
kind: fix
status: queued
date: 2026-11-23
tasks: [PF7]
tags: [occlusion, hi-z, culling, gpu culling, depth pyramid, lavapipe]
what: With GPU occlusion on, wall pieces and lamp posts at the right and bottom edges of the crowd town were missing.
why: The test clamped its texel to textureSize(pyramid, level) - 1; lavapipe returned level 0's size there, so a fetch past a level's edge read 0, the nearest depth, and every box touching that edge looked hidden.
how: "Each level's last texel is max(size >> level, 1) - 1 from the pyramid's own size (Vulkan's floor halving), the same as the CPU mirror kke::HiZPyramid."
purpose: An out-of-range fetch must never decide that something is hidden; KKE_GPU_OCCLUSION=0 gives the picture without the test for A/B.
source: job sheet TEST-PF7-gpu-occlusion
---

## Lesson (cloud-tested; PC numbers pending)

Occlusion culling is only safe when every read of the depth pyramid is inside the level it reads. A texel
fetch past the edge returns 0 on robust devices, and in Vulkan's 0-near depth that is "something right in
front of the camera", so the box is culled. Compute each level's size yourself (floor halving, never below
1) and clamp to it; don't trust a query that a driver may get wrong.

How it was found: the depth pyramid and the slots were dumped at one frame and the test replayed on the CPU
(`kke::HiZPyramid`). The pyramid matched the GPU's level for level; the GPU's chosen texel was one past the
last column (18 at a level 18 wide), and its depth read 0.

Before blaming the pyramid's contents, rule out the cheap things with a picture diff against occlusion off:
alpha cut-outs (the occluders must cut the same texels the camera pass cuts), back-face culling, and level
cross-fades (a dithered copy is solid in the occluders), which this change all handles.
