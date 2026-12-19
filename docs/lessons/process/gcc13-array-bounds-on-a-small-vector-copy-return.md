---
id: process/gcc13-array-bounds-on-a-small-vector-copy-return
title: "GCC 13 warns array-bounds on returning a copy of a vector known to hold under two items"
area: process
kind: fix
status: queued
date: 2026-12-19
tasks: [G781]
tags: [cpp, warnings, gcc, spline]
what: "catmullRomThrough began with `if (n < 2) return pts;`. GCC 13 inlined that copy into a memmove and, knowing n < 2, warned -Warray-bounds (offset 12 out of bounds [0, 12]) on BUILD's gate. A false positive, but the gate holds zero warnings. Now the one point is pushed into the output vector, which is returned."
why: "A warning on the gate blocked the merge of the paths patches; GCC's range info after an early size test makes whole-vector copies look out of bounds."
how: "Declare the output first; for n < 2 push the single element (if any) and return the output (NRVO, no range copy). Same result: empty for none, the point for one."
purpose: "Zero warnings on GCC 13 gates for the shared curve code."
proof: [engine/src/Spline.cpp]
source: "BUILD g1222 gate, 19 Dec"
---

## Keep in mind

An early `return input;` after a `size() < k` test is a known GCC 12/13 -Warray-bounds and -Wstringop-overflow trap: build the result instead.
