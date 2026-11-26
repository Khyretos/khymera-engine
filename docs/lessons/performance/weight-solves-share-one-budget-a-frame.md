---
id: performance/weight-solves-share-one-budget-a-frame
title: "The weight solvers share one budget a frame, the objects taking turns"
area: performance
kind: fix
status: queued
date: 2026-11-26
tasks: [225]
tags: [stress, weight, solver, blast, spikes, frame time, structures, breakables]
what: "CB 2026-11-26: after a C4 the frames took 17-25 ms in the cloud in ScriptBreakables::update, all of it the weight solvers. Each CB house (1 477 pieces, 3 800 bonds) ran 64 conjugate-gradient iterations a step, for about 45 steps after every change: at the match start, after one cracked bond and after the blast."
why: "60+ fps (Kees), and the frame after a blast is the one people watch."
how: "RigidBreakables::stressWorkPerStep (160 000 bond-iterations a step, all objects together): each pending object gets the iterations its bond count allows from what is left, at least one, and the next step starts after the object that went first. Still deterministic (counts, not clock time), so replays and the network agree. Cloud CB c4throw run: the slowest breakables step went from 40 ms to 9.9 ms (median 10.3 to 6.1 ms); the house's re-check after the blast took 72 steps instead of 45 and broke the same 68 bonds."
purpose: "Any game with large breakable structures (CB houses, KD buildings, the destruction demo's crane building)."
kees: "60+ fps"
source: "Cloud CB MVP52 run with KKE_LUA_SLOW_MS and per-phase timing (coordinator 2026-11-26 00:50). Test ScriptBreakables.AfterABlastTheWeightSolvesShareOneBudgetAStep."
settings:
  - name: RigidBreakables::stressWorkPerStep
    default: "160000"
    range: "0 (no limit) or 20 000-1 000 000 bond-iterations"
    does: how much weight solving a step may do; less is shorter frames but a weakened wall gives later
related: [destruction/stress-solver-makes-things-fall]
---

## Lesson

Find the part first: the slow frame log said "breakables.update", timing its
phases said the weight solver, and its own log said which objects and how many
iterations. A solver that already carries on next step when it runs out of
iterations is spread over frames by giving it a budget shared by every object,
not a fixed count each: four houses at 64 iterations is four times the frame.
Count the budget in work (iterations x bonds), not milliseconds, so the result
stays the same on every machine.

## Proof [proven, cloud run; PC numbers theory]

Cloud CB c4throw, 900 frames, with and without the budget: slowest breakables
step 40 ms vs 9.9 ms, the same bonds broken (house 68, outer wall 52). The PC
should be about 3 to 4 times faster (theory until a PC profile).
