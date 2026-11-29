---
id: performance/count-allocations-per-module
title: A capture says who allocates
area: performance
kind: method
status: queued
date: 2026-11-23
tasks: [111]
tags: [performance, allocations, profiler]
what: "Nobody knew how many heap allocations a frame makes or which system makes them."
why: Allocations decide whether an arena or a pool is worth building; guessing wastes weeks.
how: A capture with KHY_ALLOC_STATS=1 writes the allocations a frame and each module's share into the trace file and the log.
purpose: Before optimising memory, count it per system and compare with the frame time.
settings:
  - name: KHY_ALLOC_STATS
    default: 0
    range: 0 or 1
    does: Counts heap allocations during the run (the capture reports them).
proof: []
---

## What happened

The profiler could show allocations in the Performance panel only. Task 111 needed them for three demos without clicking.

## The fix

`Profiler::buildJson` adds `khyAllocations` (frame average, KB, worst, modules) and `lastCaptureSummary` prints it, both when counting was on.

## How to check it

`KHY_ALLOC_STATS=1 KHY_PROFILE=trace.json:150@150 ./game`, then read `khyAllocations` in the file. Cloud result: 400-1,070 allocations a frame in three demos, mostly RmlUi's update and developer panels, worth 0.01-0.05 ms: no arena needed.

## Lesson

Count before building: at a few hundred allocations a frame the allocator is not the bottleneck.
