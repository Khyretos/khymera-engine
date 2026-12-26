---
id: physics/a-held-blade-follows-its-hand
title: A stiff FEM blade held at the grip follows the hand, it does not trail like a rope
area: physics
kind: fix
status: merged
date: 2026-11-15
tasks: [182]
tags: [femfx, fem, sword, held item, kinematic, pinned, cg, solver, iterations, whip, bend]
what: "The soft-body lab's steel sword, its grip vertices kinematic and driven by the hand, trailed the swing by up to 1.5 m: the point stayed put while the grip moved, and swung after it like a rope. Raising Young's modulus from 3e8 to 2e11 changed nothing."
why: "Task 182: held items are FEM bodies; a sword must move with the hand and bend only where it hits something."
how: "Two causes. FEMFX's implicit solve is conjugate gradients with a capped number of iterations (60 by default), and each iteration carries the grip's push only about one cell further along: a 24-cell blade never felt its grip within a step (stiffness can't help, the solve stops first). Fix: (1) the blade gets 300 CG iterations (Host::SpawnOptions::solverIterations, PhysicsModule::TetSpawnOptions::solverIterations) and 12 cells along it (fewer fail FEMFX's tet aspect check, FmFinishTetMeshInit -1); (2) every free vertex of a driven part gets the change of the driver's rigid motion over the step at once (Lab::drivePart: velocity += follow x (v_frame_now - v_frame_before)), like warm-starting the solve with the rigid answer. What is left to FEM is the real bend: contacts and the whip. A free swing now whips under 3 cm; on the shield the point bends 10-11 cm and springs back to 4 mm."
purpose: "Anything long and stiff held or driven at one end in FEMFX (swords, spears, poles, a rope bridge's planks): predict the rigid motion, give it enough iterations, and measure the bend against the straight pose."
kees: "a steel sword that bends and springs back (task 182 goal)"
source: task 182 thread, 2026-11-15
settings:
  - name: LabOptions::swordIterations
    does: "FEMFX CG iterations for the blade; 300 default. 60 (FEMFX's default) trails the hand; 2000 follows exactly at ~3x the cost."
  - name: LabOptions::followHeld / followFlesh
    does: "Share of the driver's change of motion given to the free vertices at once: 1 for held items (bend only from contacts), 0.7 for flesh (keeps some wobble)."
proof: [tests/test_soft_body_lab.cpp (SoftBodyLabScene.TheHeldBladeFollowsItsHandInsteadOfTrailingLikeARope), "khy_physics_lab bodycase shield (the bend it prints)"]
related: [physics/a-kinematic-hand-is-not-infinitely-strong, performance/soft-bodies-wake-only-where-hit]
---

## Details

How it was found: a throwaway lab mode held a sword level by its grip and
then lifted the grip at 1 m/s (the test above does the same). With 60 iterations the
point first went *down* (the blade turned about its middle) whatever the
stiffness; with 300 it rose with the grip within 4 steps; with 2000 at once.
Kinematic vertices themselves are fine: FEMFX moves them by the velocity you
set (aim it at where the driver will be after the step, from where the vertex
is now, so nothing drifts).

## Soucouyant result (2026-11-16)

Merged at fa7a271d (0 warnings, 3181 pass). Proof: showcase/physics/task182/ (videos, perf.csv). Open (182c): the clips need re-recording without the player in front of the camera.
