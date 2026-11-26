---
id: performance/weight-solve-in-node-space
title: "Solve the weight for the pieces' moves, not the bonds' forces: 312 slow steps become 17"
area: performance
kind: technique
status: queued
date: 2026-11-26
tasks: [225]
tags: [stress, weight, solver, conjugate gradients, displacement method, stiffness, warm start, frame time, breakables]
what: "CB c4throw in the cloud, weight solve at 1% of g: 312 breakables steps over 6 ms, 16 003 iterations. The bond form solves every bond's force; a house carries its weight many ways, so a solve cannot start from the last one and every re-check after a crack starts from nothing."
why: "60+ fps (Kees). Coordinator 2026-11-26: take the better solver, prove it with the same run and the same bonds breaking."
how: "StressSolver::nodeSpace (default on): solve K u = weight for each free piece's small move and turn u, K = J^T P J (each bond a spring as stiff as its joint), preconditioned by each piece's own 6x6 block, and read the forces back as f = -P J u. Those are the same forces (test StressSolver.TheNodeFormFindsTheSameForcesAsTheBondForm, within 0.2%), but u is unique, so each solve starts from the last one's moves. RigidBreakables::stressTolerance went to 0.03% of g, which this form can afford. Same CB run: 17 steps over 6 ms (was 312), 1 948 iterations (was 16 003), and the same breaks as an exact solve: house 461, 462, 464, 465; outer wall 7, 20, 22, 49, 50, 73, 85, 89, 94."
purpose: "Every structural breakable (CB houses, KD buildings, the destruction demo)."
kees: "60+ fps"
source: "The displacement (direct stiffness) method of structural analysis, Przemieniecki 1968, Theory of Matrix Structural Analysis; block-Jacobi preconditioned conjugate gradients, Shewchuk 1994."
settings:
  - name: StressSolver::nodeSpace
    default: "true"
    range: "true / false (the bond form)"
    does: solve for the pieces' moves (unique, warm start always right) instead of the bonds' forces
  - name: RigidBreakables::stressTolerance
    default: "0.0003"
    range: "0.0001-0.01 of g"
    does: when a weight solve counts as done
related: [performance/weight-solve-stops-at-one-percent, destruction/stress-solver-makes-things-fall]
---

## Lesson

Pick the unknowns that have one answer. A redundant structure has many sets of
bond forces that hold it up but only one way its pieces settle, so solving for
the settle lets every solve carry on from the last and stop being a fresh
start after each crack.

A cascade follows the timing of its breaks: a looser solve (1% or 0.1% of g)
lands a break a step earlier or later and the rest of the wall comes down
differently (0.1%: house 521, wall 72). Check "the same bonds" against an
exact solve, not against the old run.

## Proof [proven, cloud run and engine tests; PC numbers theory]

Cloud CB c4throw, 1000 frames, the same scripted C4 throw, a temporary timer
printing each step over 6 ms (not kept). The first breaks are the same in every
form and tolerance: the house 461 bonds at 7.03 s, the outer wall 7 at 8.05 s.
