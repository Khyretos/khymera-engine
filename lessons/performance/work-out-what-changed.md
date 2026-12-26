---
id: performance/work-out-what-changed
title: Work out what changed, not everything again
area: performance
kind: technique
status: merged
date: 2026-11-09
tasks: [PF2b]
tags: [skeleton, ik, tennis, performance]
what: The tennis arms asked for all 66 bones after every small IK step.
why: Most of that work repeated itself.
how: Recompute only the changed part of the bone tree; see the body.
source: thread lesson file perf/pf2b/lesson.md
---

## The lesson as written by its thread

**The idea.** A skeleton is a tree: each bone's place in the body is its parent's place times its own turn. The tennis arms asked for the whole tree (66 bones) after every small step of the IK, about 17 times a player a frame, even when only the arm's 3 bones or a hand's fingers had moved. A bone's place only depends on the bones above it, so after you turn the elbow, only the elbow, the wrist and the fingers can have moved. `khy::updateModelBelow` recomputes just that branch. Same answer, a fraction of the work: the players' bodies went from 51 ms to 10 ms a frame on the cloud's 4 cores, and to 3.3 ms once the 100 bodies were spread over those 4 cores (each body only touches itself, so they can be worked out side by side and handed over in order afterwards).

This is the same trick a spreadsheet uses when you change one cell: it recomputes the cells that depend on it, not the whole sheet. Unity and Unreal call it "dirty flags" on transforms.

**Tested.** Same build, old way vs new way (`KHY_SKELETON_BRANCHES=0` vs 1), one thread vs four: the fingerprint of every pose was the same at frames 300 and 600. Two new tests check it bone by bone, to the bit.

**The surprise: the same maths, different bits.** The old program and the new one did *not* give the same bits, even though the steps are the same. The reason: the engine is built with `-mfma`, which lets the compiler turn `a * b + c` into one "fused multiply-add" instruction that rounds once instead of twice. Whether it does depends on how the code around it is arranged, so moving code changes which sums get fused. Built with fusing off (`-ffp-contract=off`) on both sides, the old and new programs agreed on all 109,100 numbers.

**Try it yourself.** In Python (with numpy), 32-bit floats:

```python
import numpy as np
a, b, c = np.float32(0.1), np.float32(3.0), np.float32(-0.3)
two_roundings = np.float32(a * b) + c                       # multiply, round, add, round
one_rounding  = np.float32(float(a) * float(b) + float(c))  # like a fused multiply-add
print(two_roundings, one_rounding)                          # 0.0  -7.450581e-09
```

Same formula, different answer in the last bits. When results must match across builds (replays, lockstep online play), compile that code with fusing off, as the engine already does for `LodChain.cpp`.

From the thread lesson file perf/pf2b/lesson.md.
