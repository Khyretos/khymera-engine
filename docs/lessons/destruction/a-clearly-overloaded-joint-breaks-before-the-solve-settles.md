---
id: destruction/a-clearly-overloaded-joint-breaks-before-the-solve-settles
title: "A clearly overloaded joint breaks before the weight solve settles"
area: destruction
kind: fix
status: queued
date: 2026-12-21
tasks: [G1019]
tags: [stress, weight, solver, collapse, conjugate gradients, breakables, KD]
what: "KD house with its front columns blown stayed up: joints broke under weight only after the weight solve converged, and a house that is coming down is nearly a mechanism, so the solve took ~0.5 s per break. The worst joint read 30-50x its limit from the first iterations of each solve."
why: "Kees 21 Dec: saw columns explode in the film but no collapse."
how: "Break early when ratio > stressEarlyMargin (1.5) x sqrt(residual / 0.02 g); 2x solver work for 1.5 s after a break (5 s cap per run). Cloud model: upper storey 62% -> 0% standing 9 s after the charges, down at 3.5 s; bench brick houses end the same (+7% solve ms). Test WeightCollapse.*; KHY_WEIGHT_FAST=0 = before."
purpose: "Every structural breakable that loses its supports: KD buildings, CB houses, the destruction demo."
kees: "If it's a collapse that should have happened, there was none."
source: "Cloud standalone model (current RigidBreakables + Jolt) of the KD meteor house with KD's strip charges; a per-solve trace of residual and worst ratio (temporary, not kept)."
settings:
  - name: RigidBreakables::stressEarlyMargin
    default: "1.5"
    range: "0 (off) - 100"
    does: how many times its limit a joint must carry to break before the solve settles (scaled up by sqrt of the residual)
  - name: RigidBreakables::stressBurst
    default: "2"
    range: "1 (off) - 16"
    does: weight-solve work multiplier for 1.5 s after a break, at most 5 s per run of breaks
related: [destruction/stress-solver-makes-things-fall, performance/weight-solve-stops-at-one-percent]
---

## Lesson

An iterative solver's answer is good enough to act on long before it has
settled, when the decision has a wide margin. A joint at 40x its limit
breaks whatever the last digits say. Scale the margin with how unsettled
the solve still is, so a joint near its limit still waits for the settled
answer and lightly damaged buildings keep standing.

## Proof [proven, cloud model and engine test; PC film owed]

KD-like house, strip charges 6 x 400 000, radius 3.3: before 62% of the
upper storey standing at 9 s (one weight break every ~0.5 s); now 0%, down
3.5 s after the first charge, weight solve 0.7 s CPU over 10 s instead of
1.0-1.5 s. 4 G616 bench houses: 70% standing both ways, 31 vs 19 weight
breaks, 1757 vs 1648 ms. Tests WeightCollapse.AHouseWithoutItsGroundFloorBringsItsUpperStoreyDown
and WeightCollapse.AnIntactHouseLosesNoMoreThanBefore.
