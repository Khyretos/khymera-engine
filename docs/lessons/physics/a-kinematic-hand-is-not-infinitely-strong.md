---
id: physics/a-kinematic-hand-is-not-infinitely-strong
title: A scripted hand gives when its blade meets a shield, or the shield shatters
area: physics
kind: fix
status: merged
date: 2026-11-15
tasks: [182]
tags: [femfx, fracture, shield, wood, sword, kinematic, chips, stress]
what: "The lab's wooden shield shattered into ~150 pieces on the first sword hit, at any fracture threshold up to 1e6 Pa: the hand was kinematic, so it drove the blade on into the board as if the arm were a machine, and the stress went everywhere."
why: "Task 182: a wooden shield that chips where it is hit."
how: "The swing stops where the blade's point is bent more than handGives (6 cm) from a straight blade in the hand: the hand holds there and comes back (Lab::step). The swing is aimed so the point first touches the board a little above the target and ends swordPress (8 cm) into it (Lab::swingFor). The wood breaks at 1e7 Pa, like real wood (1-5e7), not the demo preset's 8000 (that number belongs to the preset's scaled-down stiffness and soft impacts). Settle, then arm (BUG-043) still applies: the board hangs on its strap at rest. Result: 11 chips round the impact, the rest of the board whole."
purpose: "Any scripted (kinematic) driver that hits FEM things: a hand, a hammer, a car on rails. Give it a limit (force, bend or penetration) where it stops, then tune the breaking stress with real-world values."
kees: "a wooden shield that chips (task 182 goal)"
source: task 182 thread, 2026-11-15
settings:
  - name: LabOptions::handGives
    does: "m of bend at the blade's point where the swinging hand stops; 0.06 default."
  - name: LabOptions::wood.fractureStressThreshold (panel Shield strength)
    does: "Pa; 1e7 default: 11 chips from one cut. 3e6: 27 chips. 3e7: none. 1e6 and below: shatters."
proof: [tests/test_soft_body_lab.cpp (SoftBodyLabScene.ASwordOnTheShieldChipsItBendsAndSpringsBackAndNeverGoesThrough), "kke_physics_lab bodycase shield"]
related: [physics/a-held-blade-follows-its-hand, physics/hits-add-up-on-femfx-breakables]
---

## Details

`kke_physics_lab bodycase shield` with LAB_WOOD=<Pa> shows the chips per
threshold. Without the hand giving way, the threshold barely mattered below
1e6 Pa: the blade's point was 27 cm "inside" the board's line and the whole
board carried the load. With it, the blade's point bends ~11 cm, the hand
stops, chips come off round the impact only, and the step costs ~5 ms on one
cloud core while the chips fly (1.5 ms a few tenths of a second later, 0 once
they sleep).

## Soucouyant result (2026-11-16)

Merged at fa7a271d (0 warnings, 3181 pass). Proof: showcase/physics/task182/ (videos, perf.csv). Every phase holds 60 fps.
