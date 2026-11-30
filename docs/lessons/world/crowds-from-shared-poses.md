---
id: world/crowds-from-shared-poses
title: Draw a crowd from a few shared poses
area: world
kind: technique
status: merged
date: 2026-11-01
tasks: [F73]
tags: [crowds, animation, instancing, performance]
what: 300 walkers drawn from a few shared poses instead of one skeleton each.
why: Big crowds must be cheap.
how: ModelModule::setSharedPose; see the body for the numbers.
source: thread lesson file lessons/crowds-shared-poses.md
---

## The lesson as written by its thread

Tested in khymera-engine for F73 (`ModelModule::setSharedPose`): 300 walkers went
from 600 draws to about 40, and from 300 skinning passes to at most 16.

### The idea

People in a crowd walk the same loop. Instead of posing and skinning every
person, pose and skin **N copies** of each looping clip, offset in time
(N = 8). Then draw everyone on a copy in one instanced draw:
- vertex buffer 0 = the copy's skinned vertices
- vertex buffer 1 = each person's matrix and tint

(Unreal's Animation Sharing plugin works the same way.)

### Steps

1. Give each copy a key of model + clip + speed + copy index. Spread people
   over the copies with a hash of their id, not `id % N`, so that neighbours
   aren't in step.
2. When a person joins a copy, set their clip time to the copy's time. Their
   own animation events then still fire in step with what is drawn.
3. Do correctness first. Every place that reads a person's skinned buffers
   (single draws, shadows, motion vectors, ray tracing) goes through one
   helper, `drawnSkin(inst)`, which returns the copy's buffers. With that in
   place, the instanced batch is just a speed-up on top.
4. Remove unused copies at the start of the next frame, not straight away.
   A crowd flips between walk and idle all the time.
5. Fall back to the person's own pose whenever they need one: a pose
   modifier, a ragdoll override, blend shapes, a face, or edited bones.

### Testing without a GPU test harness

- Expose counters to scripts (`models.stats()`: draws, instanced, shared,
  copies). A demo script can then log them in both modes.
- Load the Vulkan validation layer with
  `VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation`. Turn on best practices
  once to prove that messages do get reported, then look for `VUID-` lines.
- On a software rasterizer, FPS measures the rasterizer, not your change.
  Report draw and dispatch counts, and measure frame time on real hardware.

From the thread lesson file lessons/crowds-shared-poses.md.
