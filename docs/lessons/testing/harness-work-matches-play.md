---
id: testing/harness-work-matches-play
title: Test-harness shortcuts must cost what play costs
area: testing
kind: fix
status: merged
date: 2026-11-14
tasks: [159, 162c]
tags: [harness, fps, videos, profiles, light probes, determinism, KKE_FIXED_DT, KKE_SHOTS]
what: Under the test harness the live light probes relit 64 probes a frame on the main thread, every frame; walk_demo showed 46.8 fps in harness profiles and videos against 423 fps in play.
why: Videos and profiles are how Kees judges speed; a harness that does more work than play makes every number from it wrong and sends optimisation the wrong way.
how: The harness slice now runs on the worker as in play and relights a count sized to the grid (the grid once in about 30 frames, 4 to 32 probes), waited for to its end so every run lights the same; the instant-bounce build uses the same count.
purpose: Any "same every run" shortcut in the harness (fixed counts instead of time budgets) must be sized to match what a player's frame does, and stay off the main thread when play keeps it off.
settings:
  - name: KKE_PROBES_TIMED
    default: 0
    range: 0 or 1
    does: 1 keeps the play time budget for live probes under the harness too, and (task 162c) a probe bake in play's 4 ms slices instead of a whole bounce in one frame (not the same light every run).
  - name: LightProbeGrid::kHarnessSweepFrames
    default: 30
    range: frames (code constant)
    does: Under the harness, live probes go through the grid once in this many frames (slice 4 to 32 probes).
proof: []
---

## What happened

The PC profile of walk_demo (252 probes, 3.0 million triangles, 13,079 model copies) under
`KKE_FIXED_DT=60` showed 46.8 fps and 18.7 ms a frame in "light probes"; the same demo with a plain
`KKE_BENCHMARK=30` ran at 423 fps. The harness (any of `KKE_FIXED_DT`, `KKE_SHOTS`,
`KKE_QUIT_AT_FRAME`, `KKE_INPUT_RECORD/PLAYBACK`) swapped the probes' time budget for a fixed
64 probes a frame on the main thread, so that every run lights the same. 64 was fine in a small
room and far too much in a big level; and play had moved the work onto a worker on 2026-11-01,
the harness never did. (The first reading was the instant-bounce build never finishing;
walk_demo does not use instant bounce: it was the live sweep, which by design never ends.)

## The fix

`engine/src/Application.cpp` `stepLiveLightProbes`: the harness slice goes to the same worker as
play, relights exactly `LightProbeGrid::harnessSlice(probes)` probes (ceil(probes / 30), 4 to 32;
`engine/include/kke/LightProbes.h`), and `joinLiveLightProbes` waits for it to finish instead of
stopping it, so the light is the same every run. The frame only pays what the worker did not hide
behind the drawing. The instant-bounce build under the harness uses the same count instead of 64.

## How to check it

`tests/test_probe_transfer.cpp`: `AHarnessSliceGoesThroughAnyGridInAboutThirtyFrames`,
`AHarnessBuildOfTheBiggestDemoGridFinishesWithinThirtyFrames` (walk_demo's box: 28 frames),
`HarnessSlicesOfLiveProbesLightTheSameEveryRun`. On the PC: walk_demo under `profile.sh` before
and after, against plain `KKE_BENCHMARK`; two harness runs give the same frames (TEST-159.md).

## Lesson

A test mode that trades a time budget for a fixed amount of work must size that work to the
scene and keep it where play keeps it; otherwise the "repeatable" numbers measure the test mode.

## Soucouyant result (2026-11-14)

Merged at 1c6f4808: the probe step went from 18.7 ms to 0.04 ms, and
walk_demo under the harness from 46.8 to 307.8 fps, with byte-identical
frames. The harness is still about 20% slower than play (record 2.68 vs
2.12 ms, simulate 0.16 vs 0.06 ms; shadows and the fixed step are the
suspects): task 159b. It was the run length, not the work: the benchmark
counted wall seconds, so the harness run played 460 s of the 95 s tour and
stood at the campfire most of the time. See
[harness-measures-the-same-game](harness-measures-the-same-game.md).

## Again in task 162c

The world builder's reseed video showed 2 and 0 fps for a frame at every
new dungeon. Its bounce-light bake (`probes.bake`) ran a whole bounce in one
frame because the video ran under `KKE_FIXED_DT`; in play it goes in 4 ms
slices. `KKE_PROBES_TIMED=1` now covers bakes too, so a speed video can show
the play cost.
