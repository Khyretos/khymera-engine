---
id: performance/take-a-level-down-in-one-call
title: Take a level down in one call, build it up over frames
area: performance
kind: fix
status: merged
date: 2026-11-15
tasks: [162d]
tags: [hitch, lua, remove, physics, models, breakable, frame budget, coroutine]
what: "Every new layout in the world builder cost one frame of 28 to 150 ms on the PC (Scripts.update), shown as 0 to 2 fps."
why: "Removing ~1500 models and ~1000 bodies one call each: every call searched the script's whole list and erased from it (n squared), and Jolt removed bodies one by one. Then the crates: a breakable works out its pieces when made (a few ms each), three in one frame."
how: "models.remove and physics.remove take a list (one pass, a hash set, Jolt's RemoveBodies/DestroyBodies once). The layout is laid out by a coroutine a few rows a frame; at most 16 pieces a frame; breakables one a frame."
purpose: "Any script that clears or rebuilds a place: level restart, procedural regeneration, streaming a room out, a sandbox reset."
settings:
  - name: models.remove(list) / physics.remove(list)
    default: one id
    range: an id or a list of ids
    does: "A list goes in one pass, however long."
  - name: BUILD_ROWS
    default: 4
    range: rows a frame (wfc_world.lua)
    does: "How much of the next layout is laid out per frame."
  - name: PER_FRAME
    default: 16
    range: pieces a frame (wfc_world.lua)
    does: "Most pieces placed in one frame while it fills; a slow frame doesn't make the next place more."
proof: [tests/test_rigid_world.cpp, demos/wfc_demo/scripts/wfc_world.lua]
---

## What happened

The PC ran the world builder with `HITCHES=1` (task 162c): the solver and
the light probes were fine, but `Scripts.update` took 28 to 148 ms in the
frame a new layout started. In the cloud, frame by frame
(`profile.modules`), what was left after the batch removal was one breakable
crate frame of 12 ms.

## The fix

- Engine: `RigidWorld::remove(std::span<const BodyId>)`; Lua
  `physics.remove(list)` and `models.remove(list)`.
- Demo: `clear()` passes its lists; `build()` runs as a coroutine that gives
  the frame back every 4 rows; the filling places at most 16 pieces a frame;
  crates go through a one-a-frame queue.

Cloud, the worst `Scripts.update` frame during a new layout: 13 ms before,
5 ms after (lavapipe VM, so the PC is several times faster).

## How to check it

`./khy_tests --gtest_filter='RigidWorld.ManyBodiesGoInOneCall'`, then on the
PC `KHY_OPTION_AUTO=3 KHY_OPTION_HITCHES=1 ./wfc_demo` in real time: no
`wfc hitch:` line naming Scripts.update.

## Lesson

Removing many things one call at a time is n squared when each call
searches a list: give the API a list. Building many things is fine spread
over frames: put a cap on each frame's share, and give the expensive ones
(fracture, shadows, physics shapes) a queue of their own.

## Soucouyant result (2026-11-15)

Merged with 162d (PC batch 17, HEAD 3e7b40c5, 3002 pass). The remaining hitches (Scripts.update 62-106 ms, Audio 73 ms) go on in 162e.
