---
id: physics/a-box-is-only-as-good-as-its-fit
title: A bounding box is only as good as its fit
area: physics
kind: technique
status: merged
date: 2026-11-09
tasks: [PF2c]
tags: [broad phase, physics, bounds]
what: Too-big boxes made the broad phase say 'maybe' too often.
why: The narrow phase then did needless work.
how: Fit the boxes; see the body.
source: thread lesson file perf/pf2c/lesson.md
---

## The lesson as written by its thread

**Idea.** Physics engines first ask "could these two touch?" with cheap boxes (the broad phase), and only test the exact shapes (the narrow phase) for pairs whose boxes overlap. If the boxes are too big, the cheap test says "yes" too often and the expensive test runs for nothing.

**What happened.** FEMFX wrapped each rigid box in a cube as wide as its diagonal. A tennis wall 1 x 7 x 19 m got a 40 m cube, so it overlapped every ball on its court and the next one. 75% of the physics step went to exact tests that found nothing.

**The fix.** For a box with half sizes h and rotation R, the extent on world axis i is `|R_i0|*h0 + |R_i1|*h1 + |R_i2|*h2`. That is exact for any rotation, and costs 9 multiplies.

**Try it (tested in tests/test_femfx_scene.cpp):** a 0.5 x 5 x 10 m wall at the origin and a small tet 3 m away. Old bound: 11 m out on every axis, 1 pair. New bound: 0.25 m out on x, 0 pairs. `FemfxScene.AThinWallOnlyPairsWithWhatIsNearIt` fails on the old code and passes on the new.

**Takeaway.** When a profile says "contacts" or "collision" is slow, count the pairs before optimizing the test itself: the cheapest test is the one you never run.

From the thread lesson file perf/pf2c/lesson.md.
