---
id: testing/count-a-chaotic-pile-where-the-cause-was
title: "Count a chaotic pile where the cause was, not across the whole object"
area: testing
kind: method
status: merged
date: 2026-11-14
tasks: [107c]
tags: [destruction, physics, floating point, flaky tests, low-end-pc]
what: "The Lua brick-wall blast test failed on the low-end (no AVX2) build: 6 bricks thrown out of 64 where it wanted an eighth of the wall (8)."
why: "Kees: no lazy testing, and the low-end rebuild we promise must pass the same suite."
how: "Measure the effect where the blast reached (bricks within its radius, a quarter thrown out), not as a share of the whole wall; check the new bar still fails when the effect is missing (push 0)."
purpose: "Any destruction test: a hole is where the charge was; what slumps elsewhere afterwards is chaos and follows the compiler and the CPU's maths."
---

## Lesson (tested)

After the blast, freed bricks that still hang together form loose pieces,
and the push goes to each piece whose centre is in reach. Whether a brick
flies or just slumps depends on that grouping, which is chaotic: the count
over the whole wall changed with every compiler and CPU path (GCC 13 21/52,
GCC 16 13/~52, GCC 13 now 8/64 on AVX2 and on SSE2, GCC 16 low-end-pc 6/64).
Jolt's SSE2 maths rounds differently from its AVX2/FMA maths, so the low-end
build is just one more draw from the same chaos, not a different bug.

Values: in reach (radius 1 m round the charge) 15 bricks, 7 thrown out on
GCC 13 with AVX2, on low-end-pc, and under `qemu-x86_64 -cpu Westmere`. The
bar is a quarter (4). With the push set to 0 it gives 1 of 15 and fails, so
the test still catches a blast that blows no hole.

Rule: put a test's bar on the part the cause controls directly, and prove the
new bar can still fail ([[testing/a-test-you-never-saw-fail]]).
