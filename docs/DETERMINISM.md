# Determinism: runs you can repeat

A game made with KKE should run the same way twice when it gets the same
inputs. That's what makes a bug report reproducible, a replay exact, a test
trustworthy, and a server able to check a player's run by playing it again
(docs/ANTI_CHEAT.md).

The rule, after Casey Muratori: **game code takes no entropy from anywhere
the engine didn't hand it.** No clock, no `std::random_device`, no
generator seeded by the time. Time comes from the engine's tick
(`FixedUpdateContext`), randomness from the engine's seed.

## The session seed

The engine picks one seed per run (`kke/Random.h`):

- `KKE_SEED=12345` sets it (decimal or `0x` hex; developer builds only).
- Otherwise it is fresh entropy from the operating system, so every
  playthrough still differs.
- Either way the log prints it at startup:
  `Session seed 1234... (KKE_SEED=1234... repeats this run)`.

Everything random is derived from it with `deriveSeed(sessionSeed(), "name")`:
one name per purpose, so adding randomness in one system doesn't shift the
numbers of another.

## The tick hands you time and a seed

`fixedUpdate(const FixedUpdateContext& ctx)` gets everything a tick may
depend on:

| Field | What |
|---|---|
| `fixedDt` | this tick's step (1/60 s, times the time scale) |
| `tickIndex` | the tick's number |
| `simTime` | simulated seconds up to the end of this tick |
| `tickSeed` | this tick's seed: `tickSeed(sessionSeed(), tickIndex)` |
| `wallTime` | the frame's real time, for display only |

Use `simTime` for "how long ago" (`ctx.simTime - m_lastShot > 0.5`) and
`kke::Rng rng(ctx.tickSeed)` for a one-off random choice. A seed made from
the tick doesn't depend on how many numbers other systems drew first, so
adding a system never changes another one's luck. Two systems in the same
tick each derive their own: `deriveSeed(ctx.tickSeed, "sparks")`.

`wallTime` is the real clock, handed in so code has no reason to read one.
Replays and the test harness record it and play it back. Two live runs
still differ, though, so don't let the simulation depend on it.

## Lua

`math.random` starts from the session seed (the `"lua"` stream), not from
Lua's own clock-based seed. `math.randomseed(n)` works as in Lua; a bare
`math.randomseed()` takes the next seed of the VM's own series instead of
the clock. So the same seed gives the same script behaviour, run after run.
A game that wants the same world every time (a daily challenge, a level
seed shared with friends) can set `ScriptVM::Limits::randomSeed`, or call
`math.randomseed(levelSeed)` itself.

## C++: kke::Rng

`kke::Rng` (PCG32) is the generator for simulation code. It gives the same
numbers on every platform and compiler, which `std::mt19937` with `std::`
distributions doesn't, and it copies, saves and loads, so a rewind or a
replay draws the same numbers again.

```cpp
kke::Rng loot = kke::Rng::named("loot");   // derived from the session seed
if (loot.chance(0.1f)) dropRare();
int damage = loot.range(3, 8);             // both ends included
float t = loot.unit();                     // [0, 1)
kke::Rng::State s = loot.save();           // ... loot.load(s)
```

The party game, the flying demo's Random island and the character creator
took their seeds from the clock; they now derive them from the session seed.

## Replays

Every session is recorded as it plays (ENG-F54): the session seed, each
frame's time step and the input (keyboard, mouse, text, touch; the same
tape as the test harness, docs/TEST_HARNESS.md). It costs a few hundred KB
an hour. Save it, then watch it again from the start of a run:

```lua
replay.save("best_lap")          -- replays/best_lap.kkereplay; nil + reason when it can't write
replay.playing()                 -- true while a replay plays (hide the HUD, show "REPLAY")
replay.frame()                   -- frames run this session
replay.record(false)             -- stop recording (and drop what was recorded)
```

```cpp
app.playReplay("replays/best_lap.kkereplay");   // before app.run(); KKE_REPLAY=file in developer builds
```

The replay sets the session seed before the game starts, then runs the
recorded time steps with the recorded input; when it ends the player takes
over. Checked on starter_game: a 7 s run recorded in real time (uneven
frame times) and played back gives a bit-identical picture at frame 250.

Limits: the same build and the same game data (a replay is input, not
video); gamepads are polled, not evented, so a tape doesn't hold them yet;
and online games need state snapshots too (later).

## Finding leaks

```sh
python3 tools/ci/check_determinism.py              # everything, report only
python3 tools/ci/check_determinism.py games/duel   # one game
python3 tools/ci/check_determinism.py --strict     # exit 1 if anything is left
```

It lists, by file and line:

- **entropy**: randomness from the system (`std::random_device`, `rand()`,
  a seed taken from a clock). Use `deriveSeed(sessionSeed(), "name")`.
- **clock**: the wall clock read for anything but a measurement. Use the
  tick's time, or mark the line `// determinism: ok (why)` when no simulation
  reads it, such as a menu's blinking cursor.
- **generator**: `std::mt19937` and the standard distributions. The engine
  is portable, but the distributions are not: libstdc++, libc++ and MSVC turn
  the same seed into different numbers. Use `kke::Rng`.
- **measures**: a clock read that only times work for display or logs.
  These are fine. They are listed so they can move to profiler scopes later.

The engine's own infrastructure (the frame loop, the profiler, networking,
logs, crash reports, secure random bytes) is accepted by path in the
script. CI runs it in report mode for now. Once the list is worked down,
CI will switch to `--strict`.

## What's next

Tracked in the data and anticheat plan: the remaining standard generators
and hand-written `Rng` structs moved onto `kke::Rng`, and session tapes
(inputs + state hashes) on top of the test harness's input recording
(docs/TEST_HARNESS.md).
