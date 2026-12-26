---
id: destruction/stress-solver-makes-things-fall
title: Make things fall when what holds them goes (stress solver)
area: destruction
kind: technique
status: merged
date: 2026-11-08
tasks: [earlier]
tags: [stress, supports, buildings, collapse]
what: A flood fill lets a slab hang off one thin sliver forever.
why: Buildings fail when the joints left cannot carry the weight.
how: A stress solver over the bonds; see the body.
source: thread lesson file destruction/lesson.md
---

## The lesson as written by its thread

**Problem.** A flood fill ("is this piece still touching the ground?") lets a
slab hang off one thin sliver of stone forever. Real buildings fail because
the joints that are left can't carry the weight, long before the last one goes.

**Idea (NVIDIA Blast's stress solver, BSD-3, written anew).**
1. Pieces are nodes with a mass; touching pieces are joined by bonds at the
   face they share (centre, normal, area). Anchors (ground, a wall) never move.
2. Pretend one second of gravity has passed: every free node has fallen at
   9.81 m/s. Find the force and torque at each bond that would stop them all.
   That is the linear system J M^-1 J^T f = -J v. Solve it with conjugate
   gradients, a few dozen iterations, carrying on next frame if unfinished.
3. Split each bond's force into pressing, pulling, sliding, bending
   (torque / (side^3/6)) and twisting, divide by area, compare with the
   material (stone: 20 MPa pressed, 1 MPa pulled). Over 1 = it gives.
4. Break only the worst few, solve again: the load moves to the neighbours,
   and either they hold or the collapse spreads.

**Gotchas we hit.**
- A redundant structure can carry its load many ways. Scale the
  preconditioner by bond area, or a sliver ends up carrying as much as a
  whole face and snaps first.
- Don't warm-start from the old forces after something broke: leftover
  forces balance among themselves and snap a perfectly good column.
- Two different materials meeting (stone on steel) need a grip factor, or
  a blasted wall never leaves stone stuck to its frame.
- Make the standing part a static body; only what lost its path to an
  anchor becomes dynamic. Cheap, and nothing sways or sinks.

**Check it.** A 10-block column: bond i carries (10 - i) x m x g, nothing
sideways. A 4-block balcony: tension is worst at the root. Tests:
tests/test_stress_solver.cpp, tests/test_structures.cpp.

### Lesson 3: a thing that breaks has already bounced you

When a car hits a window, the physics step resolves the contact first and
the breakables only see the hit afterwards. So the car has already
bounced off a pane that is now in pieces. The fix is to give the car back
its speed along the way it was going, minus what breaking the pane cost
(`RigidBreakables::Options::breakThrough`, or by hand after `shatter()`).
Do it once per thing broken: if you also do it for every shard it touches
afterwards, the shards end up pushing the car faster and it flies.

Test: tests/test_structures.cpp `WhatBreaksAPaneGoesOnThroughIt`. Without
the fix the ball ends 0.83 m back in front of the pane; with it, it ends
0.25 m past it.

Two more from this phase:
- A column cut by a charge still stands on its own pieces. Real demolition
  takes the section out (`pulverize`), and cuts each column more than once.
- Long straight seams between parts let a ray, or a chisel, slip through
  to the layer below. Build a layer as one part and let the Voronoi cut
  break it up.

From the thread lesson file destruction/lesson.md.
