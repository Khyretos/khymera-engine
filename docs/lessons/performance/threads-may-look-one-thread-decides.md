---
id: performance/threads-may-look-one-thread-decides
title: Threads may look, one thread decides
area: performance
kind: technique
status: merged
date: 2026-11-12
tasks: [PF3]
tags: [threads, cloth, untangle, parallel]
what: Untangling cloth cannot simply be split over threads because each step changes what the next sees.
why: Parallel speed without wrong results.
how: Threads find candidates, one thread applies them in order; see the body.
source: thread lesson file perf/pf3/lesson.md
---

## The lesson as written by its thread

**Idea.** Some loops cannot simply be split over threads, because each step changes what the next one sees. Untangling cloth is one: putting one edge back moves vertices, and the next edge is tested against the moved cloth. Run it on four threads and the result depends on which thread got there first, so the cloth differs from run to run.

**The trick.** Split the loop into a cheap question and a rare action.

1. **Look (all threads, nothing moves):** for every edge, "could this be through a triangle?" The answer may be a wrong yes, never a wrong no, so the look keeps a little room for rounding.
2. **Decide (one thread, in the old order):** run the real test and the fix only for edges that said yes, plus any edge that an earlier fix could have changed (one of its ends moved, or it reaches the cells of a triangle that moved).

Every other edge would see exactly what its thread saw, so skipping it changes nothing. The result is the same as the old loop, bit for bit, and almost all the work ran on every core, because tangles are rare.

**What happened.** The old untangle cost about 10 ms in one update and nothing in the next three: a hitch every 4th frame. Mean time looked fine (2.97 ms), the worst frame did not. In the cloud the stress scene went from 2.95 to 0.89 ms an update on average, and its worst update from 26 to 10 ms (4 threads).

**Why "bit for bit" needed a compiler flag.** With FMA on, the compiler fuses `a*b+c` wherever it likes. Move code around and the last bit of a few results changes, and cloth is chaotic, so two correct builds drift apart within a second. Comparing old and new needs `-ffp-contract=off` on that file (`-DKHY_CLOTH_STRICT_FP=ON`), and then `KHY_CLOTH_CHECKSUM=60` prints the same hashes for both. (9a8f9b4f itself has neither switch: the old side of that check was the old untangle built inside the new tree. In one build, `KHY_CLOTH_UNTANGLE_LOOK=0` runs the old way.)

**Try it (tested in tests/test_cloth.cpp):** `Cloth.UntangleOnThreadsGivesTheSameClothAsOneThread` lays one sheet through another, runs it once on one thread and once on four, and compares every vertex position exactly. `Cloth.UntangleLookMissesNoEdge` runs it with and without the look and compares the same way; make the look a little too strict and it fails. `Cloth.UntanglesFromASheetThatJoinedThePassAsleep` is the case a code review found: it crashes on the first version of this change and passes now.

**Takeaway.** When a loop looks too tangled to thread, ask which part only reads. Let the threads do the reading, and keep the writing in one place and one order. And look at the worst frame, not the mean: a cost paid every 4th frame is a hitch, not an average.

From the thread lesson file perf/pf3/lesson.md.
