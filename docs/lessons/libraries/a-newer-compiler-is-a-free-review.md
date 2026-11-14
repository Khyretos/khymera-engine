---
id: libraries/a-newer-compiler-is-a-free-review
title: A newer compiler is a free code review
area: libraries
kind: method
status: merged
date: 2026-11-12
tasks: [102, 117]
tags: [compiler, warnings, gcc, ndk]
what: Seven dead fields went unnoticed through three compilers until NDK r29 warned.
why: Each compiler version adds checks.
how: Build with the newest compiler (GCC 16, NDK r29) while still testing on the oldest.
source: job sheet TEST-102-ndk-warnings.md
---

## Lesson

A newer compiler is a free code review. These seven fields were dead weight for weeks and three compilers said nothing. Each new compiler version adds checks, which is one more reason to build with the newest one (GCC 16, now NDK r29) while still testing on the oldest.

From the job sheet TEST-102-ndk-warnings.md (task 102, 117).
