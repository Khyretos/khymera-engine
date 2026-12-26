---
id: platforms/a-windows-program-over-2-gb-will-not-start
title: A Windows program over 2 GB will not start, so its debug info moves out
area: platforms
kind: fix
status: queued
date: 2026-12-19
tasks: [G876]
tags: [size, debug info, windows, mingw, objcopy, gdb, tests]
what: "The MinGW Debug khy_tests.exe linked at 2.48 GB and Windows refused to start it (Exec format error), so no Debug test run worked on Windows."
why: "Windows loads no program image over 2 GB. MSYS2's gcc has no -gz (smaller-debug-info), so the full DWARF of the whole engine stays in the file."
how: "khy_split_debug_info(<target>) (CMakeLists.txt, option KHY_SPLIT_DEBUG_INFO, on for MinGW): after the link, tools/packaging/split_debug.cmake moves the debug info of a file over KHY_SPLIT_DEBUG_OVER_MB (1536) to <file>.debug with objcopy --only-keep-debug, then strips it and adds a .gnu_debuglink. khy_tests calls it."
purpose: "Debug test runs work on Windows and gdb still finds every name and line."
kees: ""
source: Windows PC test run of G876 step 2, 2026-12-19 (khy_tests.exe 2.48 GB)
settings:
  - name: KHY_SPLIT_DEBUG_INFO
    default: "ON"
    range: "ON or OFF"
    does: "MinGW only: move a too-big program's debug info to <program>.debug beside it"
  - name: KHY_SPLIT_DEBUG_OVER_MB
    default: "1536"
    range: "MB, under 2048"
    does: "the size over which the debug info moves out; a smaller program is left as linked"
proof: []
related: [platforms/smaller-debug-info]
---

## What happened

The Windows PC built khy_tests in Debug for the G876 hot reload checks. The
link worked, but the 2.48 GB khy_tests.exe would not start: Windows does not
load a program image over 2 GB.

## The fix

See `how`. Only programs over the size are touched, so a normal game build
spends no extra time. The .debug file stays in bin/tests/ beside the program;
packages never hold bin/tests/.

## How to check it

On Windows (MinGW Debug): build khy_tests. The build log says
`khy_tests.exe: debug info moved to khy_tests.exe.debug (2540 MB -> ... MB)`,
`khy_tests.exe --gtest_list_tests` runs, and
`gdb -batch -ex "info line main" bin/tests/khy_tests.exe` names a source line.

## Lesson

A 64-bit Windows program still has a 2 GB image limit: keep big debug info
out of the file Windows loads.
