---
id: editor/lod-panel-reads-gpu-levels
title: LOD panel reads the levels the GPU picked - work them out from the view that drew
area: editor
kind: fix
status: queued
date: 2026-11-16
tasks: [158]
tags: [editor, lod, gpu culling, levels of detail, camera, fly away]
what: After Fly away the PC's lod-near and lod-far pictures showed the same bars (61% full, 39% L3); the panel never followed the camera.
why: "PC run of 158-13 (2026-11-16): the LOD panel must follow the editor camera; bars that move with distance."
how: "A copy the GPU culls has its level picked in gpu_cull.comp every frame and never written back, so ModelModule::lodOf returned the CPU's old value. updateLods now keeps the first view's eye and field of view; lodOf (and the new lodCensus) work a GPU-drawn copy's level out with selectLodExact from its slot's sphere, the same limits and that eye, exactly as the shader does. The panel counts every frame (up to 20000 copies, else four times a second); Drawn simpler and Triangles saved come from the census, GPU copies included."
purpose: Numbers in the editor that match what is drawn, whichever path drew it.
settings:
  - name: every frame up to
    default: 20000 copies
    range: "EditorLodUi.cpp kEveryFrameUpTo"
    does: above it the panel counts four times a second
proof: [showcase/editor/task158-14/]
---

## What happened

The levels were right on screen; only the editor's numbers were stale.
With GPU culling on (the default), the level of most rigid copies is chosen
in the compute shader, and the CPU's `Instance::lod` kept the value from
before GPU culling took the copy over.

## The fix

`ModelModule::lodNow` / `lodOf` / `lodCensus` and `m_lodEye` (set in
`updateLods` for the first view); `kke::countLodLevels` in
`kke/LodChain.h`; `EditorLodUi.cpp` uses the census every frame.

## How to check it

`EditorLod.FullShareDropsWhenTheCameraFliesAway`. On the PC:
`lod-near.png` and `lod-far.png` in `showcase/editor/task158-14/` differ, with the full bar
shrinking and L3 growing.

## Lesson

When a decision moves to the GPU, every CPU reader of its result needs
either a read-back or the same pure function with the same inputs. Keep the
decision a pure function (selectLodExact) so the second way is exact.
