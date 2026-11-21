---
id: performance/spawn-many-soft-bodies-over-frames
title: Spawn many soft bodies a few parts a frame, and make each shape once
area: performance
kind: fix
status: merged
date: 2026-11-16
tasks: [182c]
tags: [femfx, fem, spawn, hitch, frame time, bodies, loading, budget]
what: "Setting up 8 lab people (104 FEMFX objects, 43k tets) in one frame stopped it for 81 ms on soucouyant (194 ms in the cloud); then all 43k tets settled awake together (14 ms a step) and fell asleep in the same step (46 ms in the cloud)."
why: "Kees wants 60+ fps and no hitch; a set-up that stops the game for a twelfth of a second reads as a stutter, in a lab or in a fight where people arrive."
how: "Lab::beginBuild() plans, Lab::buildSome(n) spawns n parts a frame (the demo: 2, about 4 ms a frame in the cloud) in the same order as build(). Every person's cage of a body part is the same mesh moved, so it is made once a build. Spreading also staggers the settling: early people are asleep before the last ones arrive, so the awake count never reaches everyone and nobody falls asleep in the same step. A case asked for mid-build waits for the build (start() finishes a build still going, the demo queues it)."
purpose: "Any scene that adds many FEM or other heavy physics objects at once (a crowd arriving, a level piece, a respawn): budget the spawns per frame and reuse shapes; measure the slowest frame, not the average."
kees: "no hitch when 8 people spawn (task 182c)"
source: task 182c thread, 2026-11-16
settings:
  - name: "Bodies lab panel: Parts spawned a frame"
    does: "Default 2 (a person is 13 parts: 8 people take 52 frames, 0.9 s); 1 is smoothest, 40 is close to all at once."
proof: ["kke_physics_lab bodyspawn 4 2 1,2,4,8", tests/test_soft_body_lab.cpp]
related: [performance/soft-bodies-wake-only-where-hit, performance/make-first-use-things-while-loading]
---

## Details

`kke_physics_lab bodyspawn 4 <parts> 8`, cloud Xeon 2.1 GHz, 4 threads, slowest
frame (spawning plus the lab step plus the FEMFX step), until everyone is there
and 30 steps more:

| Parts a frame | Frames | Slowest frame |
|---|---|---|
| all at once | 1 | 194 ms (then 46 ms when all fall asleep) |
| 6 | 18 | 25 ms |
| 4 | 26 | 20 ms |
| 2 | 52 | about 11 ms (one-off peaks to 17 ms) |
| 1 | 104 | 7 ms |

A part costs about 1.8 ms to spawn in the cloud (FEMFX's own set-up of the tet
mesh), so the budget is in parts, not people. soucouyant is about 2.4x faster
(81 ms against 194 ms at once).
