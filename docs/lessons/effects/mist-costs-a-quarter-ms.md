---
id: effects/mist-costs-a-quarter-ms
title: Ground mist from 1.02 ms to 0.26 ms of GPU
area: effects
kind: fix
status: merged
date: 2026-11-14
tasks: [96c]
tags: [mist, gpu, performance, grid, bake, hash]
what: The ground mist cost 1.02 ms of GPU every frame, on every lit draw.
why: "Kees: best look at 60+ fps and every effect tunable; 1 ms for mist is too much of the budget."
how: Work the pattern out once per frame on a fine grid and light it once per pixel instead of per step. Same look. A 6-step fallback for rays over little ground was measured NOT look-safe and is not the default.
purpose: "Any per-pixel noise effect: bake the pattern on a grid once per frame."
source: pending lessons list (merged on soucouyant 2026-11-14)
settings:
  - name: mist quality settings
    does: see docs/api/lua/mist.yaml
proof: [showcase/rendering/task96c/]
related: [effects/mist-reacts-to-actions-and-wind]
---

## Numbers

1.02 -> 0.26 ms GPU on soucouyant (2026-11-14).

## Lesson (tested)

The shader did the same 16 hashes up to 8 times per pixel per draw; a 25 cm grid matches it within 0.06
at the worst point (0.0006 on average). Test a "smart" shortcut before shipping it: fewer steps for rays
over little ground looked free, but the mist lies at the bottom of its slab, so from above it was 10 times
worse than plain 8 steps; the test caught it before any GPU run.
