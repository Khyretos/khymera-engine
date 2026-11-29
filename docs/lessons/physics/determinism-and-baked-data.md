---
id: physics/determinism-and-baked-data
title: Deterministic games and baked data
area: physics
kind: technique
status: merged
date: 2026-10-31
tasks: [earlier]
tags: [determinism, baking, replays, network]
what: Same inputs give the same game; baked data stays identical between machines.
why: Replays, rollback and multiplayer need it.
how: "See the body: fixed steps, ordered sums, checked bakes."
source: thread lesson file lessons/determinism-and-baked-data.md
---

## The lesson as written by its thread

### 1. Same inputs, same game
- Game code gets time and randomness only from the engine.
  - Time comes from `FixedUpdateContext`: `fixedDt`, `tickIndex`, `simTime`.
  - Randomness comes from `ctx.tickSeed` or `khy::Rng::named("purpose")`.
  - Never read a clock, `rand()` or `std::random_device`.
- `std::mt19937` gives the same numbers everywhere. The `std::*_distribution` classes, `std::shuffle` and `default_random_engine` do NOT, because libstdc++, libc++ and MSVC each implement them their own way. Use `khy::Rng`: `unit()`, `range()`, `below()`, `gauss()`.
- The order in which a function's arguments are evaluated is unspecified. `glm::vec3(r.unit(), r.unit(), 0)` can draw in a different order with another compiler. Draw into locals first:
  `const float x = r.unit(), y = r.unit();`
  The parts of one declaration are evaluated in order.
- Numbers that are only for display (timings) go through `khy::Stopwatch`. Effects that only need to look alive use `app.frameTime()`.
- A choice the frame loop makes from the real clock must be recorded and played back, never made again. Example: dropping catch-up ticks after a slow tick.

Tested: `python3 tools/ci/check_determinism.py --strict` exits 0 and reports 0 entropy, 0 clock, 0 generator. CI runs it.

### 2. Prove a replay with state hashes
- Each module can return `stateHash()`. Replays record it every 60 ticks. Playback names the first tick and module that differ.
- To test that detection works, change an INPUT, not a frame time. Ticks are fixed, so without input a changed dt only moves which frame a tick lands on.

Tested on soucouyant: water_demo with an injected crate key at frame 450 was caught at tick 900 in RigidBodies. The untouched replay matched 29 of 29.

### 3. Text for authors, binary at runtime
- Scenes stay JSON or YAML. `khy_bakedata` writes a `.kkb` (FlatBuffers) file beside each one, stamped with `hash64` of the text.
- The engine uses the `.kkb` only while that hash still matches. A stale or damaged bake falls back to the text. Bakes are always checked with the FlatBuffers Verifier before anything is read.

Tested: 9.5 MB world on soucouyant: JSON 60 ms, YAML 596 ms, FlatBuffers 0.7 ms verified.

### 4. Before optimising a load path, check that something uses it
The `.ktet` bake was planned and then dropped: no game loads `.ktet` files. Tet meshes are voxelized at load time.

From the thread lesson file lessons/determinism-and-baked-data.md.
