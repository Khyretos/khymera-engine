---
id: performance/weight-solve-keeps-its-measure-across-breaks
title: "The weight solve threw its warm start away on every break"
area: performance
kind: fix
status: queued
date: 2026-12-13
tasks: [G616]
tags: [stress solver, breakables, conjugate gradients, preconditioner, warm start]
what: "While houses fell, the weight solve took 3.3 ms a step and only 10 of 105 solves finished before the next break restarted them. Every iteration took three square roots per bond and walked every bond, even dead ones."
why: "The bond stiffness was scaled by the mean joint area of the bonds left. When a joint broke, the mean moved, so every saved move was off. The residual pass also redid each piece's motion once per bond."
how: "Keep the mean from the first solve. Compare squares in the residual. Walk a packed list of the bonds that move a free piece. Build each 6x6 block from 3x3 parts. Optional coarseRegions moves regions as rigid blocks first."
purpose: "Any iterative solve that warm-starts: keep its scale fixed between solves, or the warm start is worthless."
---
Proof: one house 27.8 -> 22.0 ms from nothing and 24.8 -> 18.4 ms after a blast hole, with every bond's load within
0.0004 of before (`Demolition.BenchStressSolve`, KHY_BENCH_STRESS=1). With 12 regions it takes 14.9 / 11.1 ms.
The test `StressSolver.ABreakThatMovesTheMeanJointStillStartsFromTheLastMoves` fails without the kept mean
(143 against 155 steps).

Regions stay off by default. They make solves finish sooner during a collapse, so weight breaks land earlier and
the collapse plays out differently. That is more correct, but it is a different result.
