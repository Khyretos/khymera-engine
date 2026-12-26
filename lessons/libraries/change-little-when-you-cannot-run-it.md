---
id: libraries/change-little-when-you-cannot-run-it
title: When you cannot run something, change as little as you can and say so
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102]
tags: [android, ndk, untested, honesty]
what: The NDK update could not be built in the cloud.
why: "'Probably' is not a test."
how: Change only the version numbers, keep workarounds until a machine has shown the new version works, and say loudly what was not tested.
source: job sheet TEST-102-ndk.md
---

## Lesson (not tested in the cloud, said honestly)

When you cannot run something, change as little as you can and say so loudly. This commit is ten lines of version numbers. I could have also removed two workarounds that the new compiler probably no longer needs (a number-parsing detour in TiledMap.cpp written for the old Android C++ library is one). "Probably" is not a test, so they stay until a machine that can build Android has shown r29 works; removing them is a separate small step afterwards.

From the job sheet TEST-102-ndk.md (task 102).
