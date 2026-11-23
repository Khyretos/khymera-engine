---
id: performance/box2d-ray-cast-slower
title: A slower ray cast can be the library's, so test it alone
area: performance
kind: method
status: queued
date: 2026-11-23
tasks: [102b]
tags: [performance, box2d, ray cast, method]
what: "After the Box2D 3.2 update 1000 ray casts took 18% longer; it was not clear whether our wrapper or the library caused it."
why: "Chasing a slowdown in our code that is in the library costs days; a test with nothing of ours in it answers in minutes."
how: "The same 400 static shapes and 1000 rays were cast with the library alone, built against 3.1.1 and 3.2.0: the same answers, 18% slower, with SIMD on, off or native."
purpose: "When an update makes something slower, build a small program that calls the library directly on both versions with identical input."
settings: []
proof: []
---

## What happened

The crate pile got 2.5 times faster with Box2D 3.2 but ray casts went from 0.160 to 0.188 ms per 1000 rays.

## The fix

None needed: `tools/benchmarks/box2d_ray_ab` shows the same 18% gap without our code (0.231 against 0.272 ms), from 3.2's rewritten tree (nodes in pairs, vector box tests: 4% more instructions, much slower in time). At 100 rays a frame it is 0.004 ms.

## How to check it

Build `tools/benchmarks/box2d_ray_ab/ray_ab.c` against both versions (README there); both print the same sum of hit fractions, and the times differ.

## Lesson

Measure the library alone on identical input before blaming the wrapper, and weigh a slowdown against the frame: 0.004 ms of 16.7 is not worth code.
