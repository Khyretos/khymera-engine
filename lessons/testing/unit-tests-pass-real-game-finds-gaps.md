---
id: testing/unit-tests-pass-real-game-finds-gaps
title: Unit tests pass, the real game still finds the gaps
area: testing
kind: method
status: merged
date: 2026-11-01
tasks: [earlier]
tags: [lod, streaming, impostors, real game]
what: LOD cross-fades, impostors and streaming passed their tests and still had gaps in a real game.
why: Unit tests check the parts, not the whole.
how: Run the feature in a real game scene before calling it done.
source: thread lesson file lessons/lod-streaming-real-game-checks.md
---

## The lesson as written by its thread

Task: add LOD cross-fades, impostors, background scene loads and terrain streaming.
All 1880 unit tests passed. Running each feature once in a tiny Lua test game found three
problems no unit test could:

1. Read the binding before writing the test script. `models.spawn(model, Vec(...))` put every
   tree at the origin, because the second argument is a table: `{ pos = Vec(...) }`.
   Check: `grep -n '"models", "spawn"' -A8 engine/src/modules/ScriptBindings.cpp`.
2. A feature that only matters far away needs the camera to reach far away. The default far
   plane is 100 m and Lua could not change it, so impostors (which start around 300 m) and
   streamed terrain were never drawn. Fix: add `camera.range(metres)`. Rule: when a log
   counter stays 0 ("cards 0"), ask what would stop it from ever happening before you
   blame the new code.
3. Old safety limits can block new features. `maxScenesPerScript = 4` made a streamed world
   fail 44 of 52 loads. Print the failure reason in the test script (`print(why)`), then fix
   the limit, and refuse early: check the limit when the async load is asked for, not after
   a worker has done the work.

Shell traps from the same session:
- `pgrep -f name` inside a `bash -c` whose command line contains `name` matches itself, so
  a wait loop never ends. Use `pgrep -x` on the binary name, or chain the commands in one script.
- `rm -f $DIR/*` is blocked by the safety check; write `"${DIR:?}"/*` or a literal path.
- Lavapipe is slow (~1 s a frame at 720p with 600 trees): keep look runs to about 40-100 frames
  and print a status line every 20 frames.

From the thread lesson file lessons/lod-streaming-real-game-checks.md.
