---
id: performance/stress-solver-fused-passes
title: The weight solver does one pass where it did three
area: performance
kind: technique
status: queued
date: 2026-11-23
tasks: [PF4b]
tags: [performance, destruction, lava, weight]
what: The solver that works out how weight flows through a structure (lava station, collapsing buildings) took 1.35-1.58 ms an iteration on a 40,000 bond block in the cloud.
why: It was a third of the lava station's step; a collapse that is solved every frame must fit a frame.
how: Dot products are summed in the pass that makes the vectors, the step and the residual are one pass, and the residual's square roots are worked out once per solve. The sums keep their order, so every force is identical.
purpose: When a solver loops over the same arrays several times, merge the loops that do not need each other's finished result, and keep the order of every sum so the answer does not change.
settings: []
proof: []
---

## What happened

A conjugate-gradient iteration in `StressSolver::solve` walked all the bonds six times (apply two passes, a dot product, the step, the residual, the preconditioner, a second dot product) and took a square root for every bond in the residual.

## The fix

`apply` returns x.y from its second pass, `precondition` returns r.z, the step and the residual share one pass, and the per-bond lever (a square root) is worked out once per `solve` call. Sums are added in the same order as before, so the result is the same to the last bit.

## How to check it

A 24x24x24 block (39,744 bonds, 280 iterations) gives the same hash of every force and torque before and after, and `MeltVolume` prints the same numbers; time per iteration fell from 1.35-1.58 ms to about 1.2 ms in the cloud. The PC perf sheet repeats it on soucouyant.

## Lesson

Merging loops over the same data saves memory traffic; the safe way to do it is to keep every sum in its old order and prove the output unchanged with a hash.
