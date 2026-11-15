---
id: testing/harness-measures-the-same-game
title: A fixed-step benchmark counts game seconds, so it measures the part of the game play does
area: testing
kind: fix
status: merged
date: 2026-11-15
tasks: [159b]
tags: [harness, benchmark, profile, fps, KKE_FIXED_DT, KKE_BENCHMARK, profile.sh, walk_demo, shadows]
what: "After 159, walk_demo under profile.sh (KKE_FIXED_DT=60) still ran about 20% slower than in play (307.8 against 384.1 fps; record 2.68 against 2.12 ms, simulate 0.16 against 0.06 ms)."
why: "The benchmark measured 90 wall seconds. At 300 fps with each frame moving the game 1/60 s, that is about 460 s of the game: the 95 s tour ended after 18 s of wall time and the rest of the run stood at the campfire, with its shadow-casting point light (six more shadow views of the models and the terrain) and the sun far lower. Play measured the tour itself. The two numbers came from different parts of the demo."
how: "Under KKE_FIXED_DT the BenchRecorder's warm-up, measured length and three views count game seconds (Application passes the game clock to beginFrame); frame times, fps, hitches and per-second rows stay wall time. The report says config.clock = 'game' and summary.game_seconds. kke_benchmark allows such a run up to 4x its game seconds on the wall (15 fps) before calling it hung. The frames drawn are unchanged; only where the run stops moves."
purpose: "A harness number is only comparable with a played one when both cover the same stretch of the game. Fix the time a run covers to the game's clock whenever the game's clock is fixed; and read 'simulate' in a profile as one whole 60 Hz tick per frame (by design: what that work costs at 60 fps), where a 380 fps played frame pays a sixth of one."
settings:
  - name: KKE_BENCHMARK
    default: "20 (seconds)"
    range: "seconds > 1"
    does: Measured length; game seconds under KKE_FIXED_DT, wall seconds otherwise.
  - name: KKE_BENCH_WARMUP
    default: "3 (seconds)"
    range: "seconds >= 0"
    does: Warm-up before measuring; game seconds under KKE_FIXED_DT.
  - name: kke_benchmark fixed-step slack
    default: "4x at KKE_FIXED_DT=60"
    range: "1 / (15 x step), at least 1 (code)"
    does: How long a fixed-step run may take on the wall before it counts as hung.
proof: []
---

## What happened

Task 159 brought walk_demo's harness profile from 46.8 to 307.8 fps, but plain play gave 384.1 fps
over "the same 90 s". The tour (`demos/walk_demo/scripts/walk.lua`, `TOUR=1`) runs on the game's
clock: about 95 s of stations, then it stands at the campfire. `profile_suite.yaml` asks for 90 s,
and `BenchRecorder::done()` counted that on the wall. Under `KKE_FIXED_DT=60` a frame is 1/60 s of
game however fast it draws, so 90 s at 307 fps = 27,700 frames = 460 s of game. The campfire's point
light casts shadows, so every frame there draws the models and the terrain six more times
(`Models.renderShadow`, `Scripts.renderShadow` = the terrain); the sun (a 900 s day) had also gone
down most of the way.

## The fix

`engine/src/BenchRecorder.cpp`, `engine/include/kke/BenchRecorder.h`: `beginFrame(t, epochMs,
gameSeconds, gameStep)`; with a game step the warm-up, `done()` and the 10/50/90% views use the game's
clock. `engine/src/Application.cpp` passes the fixed step only under `KKE_FIXED_DT`, so played
benchmarks are unchanged. `tools/benchmarks/kke_benchmark/main.cpp` scales its hang limit by the
step. Docs: `docs/PROFILING.md` "Ranking the systems", `docs/BENCHMARKS.md`.

What stays different on purpose: a harness frame runs one whole fixed tick (physics, fixedUpdate),
a 380 fps played frame on average a sixth of one. That is the 0.16 against 0.06 ms "simulate";
profile.sh wants the 60 fps cost of that work.

## How to check it

`tests/test_bench_recorder.cpp`: `AFixedTimeStepRunMeasuresGameSecondsNotWallSeconds` (2 s of game =
120 frames at 3 ms and at 40 ms a frame), `APlayedRunStillCountsWallSeconds`,
`FixedTimeStepViewsAreSpreadOverTheGame`. On the PC (TEST-159b.md): walk_demo's profile against
`KKE_BENCHMARK=90` play, the `walk: tour done` log line inside the measured stretch in both, and two
harness runs with byte-identical frames.

## Lesson

When a test mode fixes the game's clock, everything that says "how long" (warm-up, run length,
when to take pictures) must count that clock too; otherwise a fast machine measures a different,
later part of the game than a player does.

## Soucouyant result (2026-11-15)

Merged at 87603da2. The game clock is correct, shadow rendering matches play
and the frames are identical. The harness still shows 34% fewer fps than play,
by design: each harness frame runs a full 60 Hz simulation tick (simulate
0.90 ms against 0.06 ms in play). Compare harness numbers with harness numbers.
The two tours still differ in game length (68.1 s against 83.2 s).
