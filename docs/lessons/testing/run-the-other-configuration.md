---
id: testing/run-the-other-configuration
title: Bugs hide in the configuration nobody ran
area: testing
kind: method
status: merged
date: 2026-11-13
tasks: [102g]
tags: [arm, release, strict, qemu, cross compile]
what: RNNoise broke on non-x86 targets and a hair warning only showed in the strict optimised build.
why: Both passed every PC test.
how: Compile a non-PC path (cross GCC + qemu) for libraries with per-CPU code, and run tools/ci/strict_release.sh before every hand-off.
source: job sheet TEST-102g-hair-rnnoise.md
---

## Lesson (both tested in the cloud)

Two bugs, one cause: a check that only runs in one configuration. RNNoise passed everything because everything ran on a PC processor, and the missing file is only asked for on the others. The hair alarm stayed hidden because the strict optimised build ran in one place that had not run yet. In both cases the fix was small and the finding was the hard part, and both would have been found the same day by running the other configuration once. So the habit to keep: when a library has code per processor, compile at least one non-PC path before handing it off (an ARM compiler and an emulator took five minutes to install), and run the strict Release build before every hand-off, not only the debug one. And when a compiler warns about code that is right, look first for a way to write it that is plainly right; here that version was also the faster one.

From the job sheet TEST-102g-hair-rnnoise.md (task 102g).
