---
id: performance/soft-bodies-wake-only-where-hit
title: Soft bodies cost almost nothing until hit, and only the part that is hit wakes
area: performance
kind: technique
status: merged
date: 2026-11-15
tasks: [182]
tags: [femfx, fem, sleep, wake, muscle, cage, budget, bodies, performance]
what: "One FEM muscle cage per body part (11 per person, inner nodes pinned on the bone), each its own FEMFX object. A part sleeps when everything in it has moved slower than 4 cm/s for 0.4 s; a hit wakes only the part it touches. FEMFX never sleeps a pinned object hanging in the air by itself, so the lab puts it to sleep (FmCreateSleepingIsland)."
why: "Kees for task 182: see how that interacts and how much compute power that needs."
how: "Cloud, 4 threads, Xeon 2.1 GHz (soucouyant numbers in TEST-182): 8 people (43k tets) cost 0.14 ms a step while asleep, 4.8 ms average while every one of them takes a cut and an arrow (peak 41 ms in the step the shields chip), 15 ms with nothing asleep. One person: 0.03 / 1.0 / 2.8 ms. So whole bodies awake all the time do not fit next to a game on the CPU; wake-where-hit does."
purpose: "Characters with FEM flesh, props that dent: split the body into parts that sleep on their own, wake on contact, and count awake tets, not tets."
kees: "see how that interacts and how much compute power that needs (task 182)"
source: task 182 thread, 2026-11-15
settings:
  - name: LabOptions::sleep (panel Sleep below)
    does: "SleepRule: speed 0.04 m/s, seconds 0.4."
  - name: LabOptions::cage.cellSize (panel Flesh cell size)
    does: "m along the bone, 0.1 default: 4608 flesh tets a person. Cells are kept within 2.5x their width (FEMFX aspect check)."
  - name: LabOptions::allAwake (panel Nothing sleeps)
    does: "Every part sways and never sleeps: the cost without wake-where-hit."
proof: ["kke_physics_lab bodies 4 1,2,4,8 perf.csv", "physics_demo KKE_OPTION_LAB_BENCH=1 (bodies-perf.csv)", tests/test_soft_body_lab.cpp]
related: [physics/a-held-blade-follows-its-hand]
---

## Details

Phases of `kke_physics_lab bodies` (60 Hz steps, ms per step, cloud Xeon 2.1 GHz):

| people | tets | idle (asleep) 4 thr / 1 thr | every hit at once 4 / 1 (avg) | nothing sleeps 4 / 1 |
|---|---|---|---|---|
| 1 | 5,424 | 0.04 / 0.00 | 1.08 / 1.10 | 2.76 / 4.82 |
| 2 | 10,848 | 0.08 / 0.01 | 1.19 / 1.98 | 3.46 / 8.19 |
| 4 | 21,696 | 0.10 / 0.01 | 2.16 / 3.83 | 6.86 / 16.6 |
| 8 | 43,392 | 0.13 / 0.03 | 5.00 / 10.1 | 14.6 / 36.0 |

The worst single steps come from the shields chipping (8 people: 38 ms with 4
threads, 80 ms on one), not from the flesh: chips are new FEMFX pieces, all
awake at once. A real fight has one or two hits at a time, not eight in the
same step. The lab's own work (driving pins, arrows, sleep checks) is 0.01-0.3
ms.

## Soucouyant result (2026-11-16)

Merged at fa7a271d (0 warnings, 3181 pass). Proof: showcase/physics/task182/ (videos, perf.csv). Idle bodies cost about 0; 8 people awake cost 4.1 ms in the demo (3.1 ms headless on 8 threads, 15.7 ms on 1 thread); every phase holds 60 fps. Open (182c): spawning 8 people spikes once to 81 ms.
