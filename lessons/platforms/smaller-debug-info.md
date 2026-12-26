---
id: platforms/smaller-debug-info
title: Debug info is compressed and the Windows download is stripped
area: platforms
kind: fix
status: merged
date: 2026-11-21
tasks: [218, 218b]
tags: [size, debug info, strip, windows, bake, package, dwarf]
what: "Every demo was about 700 MB (the whole bin/ about 28 GB, packaging ran out of disk) and the Windows download kept its symbols."
why: "The default build type is Debug and each program links the whole engine statically with full DWARF. Players should download a small package, and a developer's disk should not fill up."
how: "CMakeLists.txt compresses the DWARF (-gz and --compress-debug-sections=zlib, option KHY_COMPRESS_DEBUG_INFO, on): about half the size and gdb reads it as it is. tools/bake now passes --strip to package.sh for the Windows download too (it only did for Linux)."
purpose: "Keep a developer's bin/ and a player's download small; ship stripped programs."
kees: "I also need to understand why the games have ballooned to be 800 megabytes a demo ... anything that is not shipped within the game or tools should not be in the game"
source: Kees voice note 25, 2026-11-16; build thread, 2026-11-21 (28 GB bin/)
settings:
  - name: KHY_COMPRESS_DEBUG_INFO
    default: "ON"
    range: "ON or OFF"
    does: "compress the debug info of GCC/Clang builds (not Apple, Android, web)"
proof: []
related: []
---

## What happened

Kees: demos grew from under 100 MB to about 800 MB. On the PC the unstripped
bin/ was about 28 GB and packaging ran out of disk.

## The fix

See `how`. Not done yet (next task): link the demos against shared engine
libraries instead of each embedding the whole engine, which is what makes
each program large before debug info.

## How to check it

Build, then `ls -l build/bin/demos/*`: programs are about half the size they
were. The Windows download: `unzip -l dist/khymera-engine-*-windows-x86_64.zip`
shows small .exe files.

## Lesson

Debug info is the bulk of a debug program: compress it, and strip what is
shipped.
