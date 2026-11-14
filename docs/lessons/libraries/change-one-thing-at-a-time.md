---
id: libraries/change-one-thing-at-a-time
title: Change one thing at a time when measuring a compiler
area: libraries
kind: method
status: merged
date: 2026-11-13
tasks: [117]
tags: [gcc 16, benchmark, compiler]
what: "'Build on the new machine with the new compiler' measures machine, settings and compiler at once."
why: Only one change per run can be credited.
how: Same machine, code, settings and GPU; only the compiler changes; then each extra switch on its own.
source: job sheet TEST-117-part1-compiler.md
---

## Lesson (for the report, to be confirmed by these numbers)

Change one thing at a time. The tempting test is "build it on the new machine with the new compiler and see if it is faster", and that measures the machine, the settings and the compiler at once. Here the machine, the code, the settings and the GPU are the same, and only the compiler changes; then each extra switch is tried on its own.

From the job sheet TEST-117-part1-compiler.md (task 117).
