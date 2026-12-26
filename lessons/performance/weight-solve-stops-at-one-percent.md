---
id: performance/weight-solve-stops-at-one-percent
title: "The weight solve stops at 1% of gravity: the same breaks, fewer iterations"
area: performance
kind: fix
status: queued
date: 2026-11-26
tasks: [225]
tags: [stress, weight, solver, conjugate gradients, tolerance, frame time, breakables]
what: "Cloud CB c4throw 2026-11-26 with a per-phase timer in RigidBreakables::step: every breakables step over 6 ms was the weight solve, nothing else (contacts, splits, settling, debris all under 0.2 ms). The four houses' start solves ran 3.5 s, and each house re-check after a single cracked bond took about 70 steps, its conjugate gradients crawling to 0.2% of g."
why: "60+ fps (Kees)."
how: "RigidBreakables::stressTolerance (1% of g, was StressSolver's 0.2%): the same CB run broke the same bonds (462, then 465 in the house) with 16 003 instead of 22 312 solver iterations, 28% fewer; 228 instead of 352 steps over 6 ms. Test ScriptBreakables.TheWeightSolveStopsAtOnePercentOfGravityAndBreaksTheSame (a long CB wall and a C4: 384 bonds both ways)."
purpose: "Every structural breakable (CB houses, KD buildings, the destruction demo)."
kees: "60+ fps"
source: "Cloud CB run with a temporary per-phase timer (not kept). The stopping rule is the usual relative-residual one for conjugate gradients (Shewchuk 1994, An Introduction to the Conjugate Gradient Method Without the Agonizing Pain, section B2)."
settings:
  - name: RigidBreakables::stressTolerance
    default: "0.01"
    range: "0.001-0.05 of g"
    does: when a weight solve counts as done; smaller is more exact and slower
related: [destruction/stress-solver-makes-things-fall]
---

## Lesson

Time the phases before guessing: the whole cost was one solver. Then ask how
exact it needs to be. A break decision compares a load to a limit; a solve
exact to 0.2% of g finds the same breaks as one exact to 1%, a third sooner.

## Proof [proven, cloud run and engine test; PC numbers theory]
