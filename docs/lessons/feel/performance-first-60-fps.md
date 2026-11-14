---
id: feel/performance-first-60-fps
title: Best look that still holds 60 fps, then scale down
area: feel
kind: direction
status: standing
date: 2026-11-09
tasks: [rule, PF1]
tags: [performance, fps, presets, budget, toaster, quality]
what: Every default picks the best-looking mode that fits 16.7 ms a frame on the target machine. Lower presets step down from there; heavier modes are opt-in.
why: "Kees: performance is key and games should run on any toaster PC; past 60 fps the player or developer decides whether to trade frames for looks."
how: "Rank every system by max(CPU ms, GPU ms) against the 16.7 ms budget (perf/lesson PF1), cut work in this order: less work, memory layout, SIMD, threads, GPU; assembly only for proven hot loops."
purpose: "When making a game, start from the defaults: they already are the best look at 60+ fps. Turn heavier modes on only as a player setting."
kees: we start with the best looking and acceptable performance meaning 60+ fps and then downscale from there, for anything higher than that the user/programmer decides if they want to lose the frames
source: Kees 2026-11-01 (biome render comparison) and 2026-11-09 02:36 (performance is key)
related: [feel/every-effect-is-tunable, feel/new-technique-is-a-mode, performance/rank-against-the-budget]
---

## The rule

- 60 fps (16.7 ms a frame) is the floor for every default, on soucouyant first and on weaker PCs by preset.
- "Performance is key, run on any toaster PC (best effort)." Every speed task follows the order
  less work, then memory layout, then SIMD, then threads, then GPU.
- Speed claims need numbers against 16.7 ms and, for videos, the fps counter on screen
  ([speed videos show the fps](../testing/speed-videos-show-fps.md)).

## How it was applied

Task PF1 profiled every demo and ranked systems by `max(CPU ms, GPU ms)` in the demo where they hurt
most; PF2 to PF6 cut the top five. Each later feature task reports its cost against 16.7 ms.
