---
id: testing/vsync-p95-is-not-what-the-screen-shows
title: Under vsync, the p95 of frame intervals is not what the screen shows
area: testing
kind: fix
status: merged
date: 2026-11-15
tasks: [148d, 148c]
tags: [vsync, fifo, frame pacing, p95, benchmark, missed refresh, night, town]
what: "The night street's bench said p95 19.5 ms (over 16.7) for weeks. A soucouyant trace showed every GPU frame at 14.2 ms (max 14.55) and the slow intervals always paired with a 13.8 ms one: 13.8 + 19.5 = two refreshes. The screen got a new picture at every refresh (1 repeat in 119 frames)."
why: "With FIFO and a frame queue, a GPU faster than the refresh runs ahead until it waits for a free screen image; the CPU's intervals swing early/late around 16.7 while presentation stays steady. A p95 of those intervals flags a smooth run as over budget and sends the work to the wrong place."
how: "kke::framePacing (kke/FramePacing.h): missed refreshes (drift behind a one-picture-per-refresh clock, in whole refreshes, never counted twice) and shown_p95_ms (how long each picture stayed on screen). The crowd bench CSV has missed_refreshes and shown_p95_ms columns; refresh from the window's monitor, only with vsync on."
purpose: "Judge vsync runs by missed refreshes, and runs without vsync by intervals. Before chasing a p95, look at the interval sequence: pairs that sum to two refreshes are pacing, a lone 33 ms is a miss."
source: "perf/task148c traces A and B (2026-11-15, idle GPU): A 0 missed, B 1 missed of 119; GPU 14.2 ms steady."
settings:
  - name: missed_refreshes, shown_p95_ms
    range: crowd bench CSV columns
    does: what the screen showed under vsync (0 and 16.67 at 60 Hz = smooth)
proof: [showcase/performance/task148c/]
related: [performance/cull-once-per-light-not-per-face, performance/rank-against-the-budget]
---

## Lesson 148d (tested on the soucouyant trace)

Three rounds treated "p95 19.4 ms" as slow frames. The fix that halved the CPU time left it at 19.5, and
the GPU trace never went over 14.6 ms. The interval list told the story at once: 13.8 then 19.5, again
and again. Print the intervals before trusting a percentile of them, and count missed refreshes for any
vsync run.

GPU headroom: adaptive VRS is now on by default (Kees OK'd the look, 2026-11-15), which took 2.7-3.4 ms off
the night street's 14.2 ms GPU frame ([[performance/variable-rate-shading]]).

## Soucouyant result (2026-11-15)

The frame pacing columns merged with 148d on soucouyant (PC batch 14, at a3ef56c7); 148d v2 (adaptive VRS on by default) merged in batch 16.
