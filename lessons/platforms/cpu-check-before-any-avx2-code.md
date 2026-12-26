---
id: platforms/cpu-check-before-any-avx2-code
title: Run the CPU check before any AVX2 code, not just before main()
area: platforms
kind: method
status: merged
date: 2026-11-14
tasks: [107, 152]
tags: [avx2, cpu, shared libraries, preinit]
what: A priority-101 constructor still died on an old CPU inside a shared library's start-up code.
why: The engine needs AVX2; an old CPU must get a message, not a crash.
how: Put the check in .preinit_array, written in plain C.
source: job sheet TEST-107-152.md
---

## Lesson (tested)

"Run this check before any AVX2 code" is not the same as "run it before main()". On Linux a shared library's start-up code runs before the program's constructors, and the dynamic linker can send that code into the program's own copies of inline functions, which were built for AVX2. Tested: a priority-101 constructor died under `qemu -cpu Westmere` inside librmlui.so; `.preinit_array` plus a check in plain C printed the message instead.

From the job sheet TEST-107-152.md (task 107, 152).
