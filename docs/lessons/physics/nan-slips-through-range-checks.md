---
id: physics/nan-slips-through-range-checks
title: A NaN slips through every float range check
area: physics
kind: method
status: merged
date: 2026-11-14
tasks: [124, 124b]
tags: [nan, mpm, water, guards, validation]
what: A NaN particle's grid index ran far outside the grid and killed the program.
why: Float comparisons with NaN are always false, so range checks pass it.
how: Clamp the integer index after the conversion or test the float's bits; count the guard's work and check only where bad data can enter (the step's first substep).
source: job sheet TEST-124.md
---

## Lesson (tested)

A NaN slips through every float range check, so a guard has to clamp the integer index after the conversion, or test the float's bits. Tested: with the old MpmWater.cpp the new CPU test kills the test program mid-run (the NaN particle's grid index is far outside the grid); after, it comes back to rest at the wall, nothing else turns NaN, and sane water keeps the same bits. Side lesson: a clean validation run only counts once a canary proves the check runs on that machine.

From the job sheet TEST-124.md (task 124, 124b).
