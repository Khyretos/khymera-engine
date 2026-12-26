---
id: libraries/measure-the-switch-not-the-feature
title: Measure the compiler switch, not only the feature
area: libraries
kind: method
status: merged
date: 2026-11-13
tasks: [117]
tags: [c++26, reflection, compile time]
what: Each new C++ feature looked like a small win, but the reflection switch doubled compile time for every file and C++26 changed std::to_string(float).
why: Costs only show across the whole tree.
how: Measure the whole tree with the switch on, and check written rules against the build itself.
source: job sheet TEST-117-parts2-3.md
---

## Lesson (tested in the cloud)

Measure the switch, not only the feature. Each new C++ feature compiled, passed its tests and looked like a small win on its own. The costs only showed when I measured the whole tree: the reflection switch doubles compile time even for files that never use it, and C++26 quietly changes what an old function writes, which one test happened to catch. And writing down a rule ("the low-end build runs anywhere") was worth checking against the build itself: it had not been true.

From the job sheet TEST-117-parts2-3.md (task 117).
