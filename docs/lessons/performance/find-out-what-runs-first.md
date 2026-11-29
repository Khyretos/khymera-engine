---
id: performance/find-out-what-runs-first
title: Find out what runs before making it faster
area: performance
kind: method
status: merged
date: 2026-11-12
tasks: [PF4]
tags: [profiling, lua, showcase]
what: Lua was the suspect for a 29% cost; timers showed it was not involved.
why: Optimising the suspect would have gained nothing.
how: Time inside the system first; see the body.
source: thread lesson file perf/pf4/lesson.md
---

## The lesson as written by its thread

**The story.** The task said "Showcase gameplay and Lua-driven bodies cost 29% in first_lua_game". Lua was the suspect. Timers inside Showcase showed Lua had nothing to do with it: the scene stands with its back to the lava station, 14 m away, and the station was melting a block and rebuilding a 9200-vertex mesh every step where nobody could see it.

**Three things to take away.**

1. **Measure inside the box before you open it.** One macro (`KHY_SHOWCASE_PART(m_app, "lava step")`) around each part gave the answer in one run: lava step 2.2 ms + lava mesh 4.2 ms of 7.9 ms.
2. **The cheapest work is the work you skip.** Asking "can any camera see it?" took Showcase from 7.25 to 0.86 ms. Making the mesh 2.3x faster, which was far more code, matters only while you look at it.
3. **Fewer instructions is not faster.** A tidier weight solver ran 8% fewer instructions and was 14% slower, because the compiler could no longer use SIMD on the fused loop. It was taken out. Time it on a quiet machine, keep what the clock likes.

**Try it yourself (tested in the cloud build).**

```bash
benchmarks/profile.sh build/bin /tmp/a first_lua_game                                       # then read "parts" in /tmp/a/first_lua_game/*.json
KHY_LAVA_UNSEEN=1 benchmarks/profile.sh build/bin /tmp/b first_lua_game                     # the lava runs unseen again: "Showcase: lava, on its thread"
KHY_START_AT=0,0.05,13,180 KHY_LAVA_THREAD=0 benchmarks/profile.sh build/bin /tmp/c first_lua_game   # look at it, inside the frame: "lava step" and "lava mesh" are back
build/bin/khy_tests --gtest_filter='MeltVolume.TheFast*'                                    # the fast mesh against the plain one
```
Break it on purpose: in `MeltVolume::rebuildMesh` change the edge slot `dx + 2 * dy + 4 * dz - 1` to `dx + 2 * dy + 4 * dz` and run the test. It fails, which is how you know the test looks at the right thing.

**Sources.** Sparse set with no clearing: Briggs and Torczon, "An efficient representation for sparse sets", 1993. Ours: used as "the vertex names its edge back" for a mesh edge table. Marching tetrahedra as before (Doi and Koide 1991).

From the thread lesson file perf/pf4/lesson.md.
