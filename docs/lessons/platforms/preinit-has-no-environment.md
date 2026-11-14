---
id: platforms/preinit-has-no-environment
title: "Code in .preinit_array can't use getenv(): read the envp it is given"
area: platforms
kind: fix
status: merged
date: 2026-11-14
tasks: [107c]
tags: [avx2, cpu, preinit, getenv, environment, glibc]
what: "The start-up CPU check ran from .preinit_array, but getenv() found nothing there, so KKE_PRETEND_OLD_CPU and the desktop window never worked."
why: "Kees's rule that an old CPU gets a plain message (and a window when started from an icon), and a switch to see that message on a new PC."
how: "Take the environment from the preinit function's third argument (envp), look names up in it by hand, search PATH by hand, and pass envp to posix_spawn."
purpose: "A player with an old PC who starts the game from an icon sees a window that says why it can't run and how to rebuild, instead of nothing happening."
source: job sheet TEST-107c.md
---

## Lesson (tested)

`.preinit_array` runs before the C library's own start-up code, and glibc sets
its `environ` there. So inside a preinit function `environ` is NULL and
`getenv()` returns NULL for every name, and `posix_spawnp()` can't read PATH
either. The loader does pass the environment as the third argument
(`void f(int argc, char** argv, char** envp)`): use that, and only during the
check (after start-up, `setenv()` may move the real environment).

Why it hid: the check itself (CPUID against the build's flags) needs no
environment, so an emulated old CPU (`qemu-x86_64 -cpu Westmere`) showed the
message and the cloud called it done. Only the parts that read the
environment broke: the `KKE_PRETEND_OLD_CPU=1` switch (soucouyant: exit 0, no
message, although the built mask was 0x1ff) and the zenity/kdialog window
(DISPLAY looked unset). A unit test that called `refuseToStart()` by hand
passed, because by then the environment is set up.

Values: glibc 2.39, a 10-line C program: `environ=(nil)` and
`getenv("FOO")=(null)` in preinit, `FOO=bar` in main. Old CpuCheck.cpp with
KKE_PRETEND_OLD_CPU=1: exit 0; new: the message and exit 86, and a stand-in
zenity on PATH received `--error ... --text=This build ... needs a CPU with AVX2`.

Rule: test start-up code by starting the real program (the test
`CpuCheck.TheStartUpPathReadsTheEnvironmentAndShowsTheWindow` runs its own
executable again), not by calling the function from inside a running one.

Sources: System V gABI, "Initialization and Termination Functions"
(DT_PREINIT_ARRAY gets argc, argv, envp); glibc csu/init-first.c (`__environ`
set in libc's own init).

## Soucouyant result (2026-11-14)

Merged (538c15d0, 3619426e, a2d478e2): on a CPU without AVX2 the programs
print the message, exit with code 86 and show a window (zenity). The
low-end build passes the wall test. Still open (task 107d): closing the
zenity box with X or Esc makes the check fall back to kdialog and show the
message twice; treat zenity's exit 1 or 5 as shown and fall back only when
it could not start.
