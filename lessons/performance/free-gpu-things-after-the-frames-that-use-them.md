---
id: performance/free-gpu-things-after-the-frames-that-use-them
title: Free GPU things after the frames that still use them
area: performance
kind: fix
status: merged
date: 2026-11-15
tasks: [165b]
tags: [vulkan, validation, buffers, pipelines, voxels, retire, scene switch]
what: Switching between the worlds demo's voxel, marching and dual small demos logged 20 Vulkan validation errors (vkDestroyBuffer and vkDestroyPipeline "currently in use by VkCommandBuffer").
why: voxel.remove and re-meshing destroyed each chunk's DynamicMeshRenderer at once; its per-frame buffers, and with the last chunk the shared mesh pipeline, were still read by the frames in flight.
how: ScriptVoxels::retireMesh hands the renderer to Application::retire, which frees it once no frame in flight reads it (the terrain already did this); see the body.
purpose: Every owner of GPU resources that can go while the game runs (a demo switch, a level unload, an edit that empties a mesh).
settings:
  - name: Application::retire
    default: "kMaxFramesInFlight frames later"
    range: C++
    does: Keeps a resource alive until the frames that recorded it have finished on the GPU.
proof: [engine/src/ScriptVoxels.cpp, engine/include/khy/ScriptVoxels.h]
---

## What happened

The PC run of task 165 (validation on) logged nine vkDestroyBuffer and nine
vkDestroyPipeline errors, the first ten of each, at every switch between the
voxel scenes' small demos (and on "more caves", which re-meshes in place).

## The fix

A chunk's mesh is a `DynamicMeshRenderer`: buffers per frame in flight and a
pipeline shared by every such mesh (freed with the last one). `dropChunk` and an
empty re-mesh now call `retireMesh`, which moves the renderer into
`Application::retire` instead of resetting it. `ScriptTerrain` already retired
its chunk meshes the same way, which is why the land scene was clean.

## How to check it

`KHY_OPTION_TOUR=4 KHY_OPTION_ONLY=voxels ./khy demo worlds` (and marching,
dual) with validation on: the log's validation summary says 0 errors.

## Lesson

Anything a recorded frame may still draw goes through `Application::retire`,
never a plain reset or delete, whenever it can go while the game runs.

## Soucouyant result (2026-11-15)

Merged in PC batch 29 at d69d5d42 (3093 pass, 0 warnings): worlds_demo at 716 fps with 0 Vulkan validation errors, the tour closes by itself; one first-build hitch of 238 ms remains. Pictures /media/development/Software/khymera-engine/showcase/3d-gameplay/task165b/.
