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

## Lua

`math.random` starts from the session seed (the `"lua"` stream), not from
Lua's own clock-based seed. `math.randomseed(n)` works as in Lua; a bare
`math.randomseed()` takes the next seed of the VM's own series instead of
the clock. So the same seed gives the same script behaviour, run after run.
A game that wants the same world every time (a daily challenge, a level
seed shared with friends) can set `ScriptVM::Limits::randomSeed`, or call
`math.randomseed(levelSeed)` itself.

## What's next

Tracked in the data and anticheat plan: one `kke::Rng` for C++ code, a CI
check that keeps clocks and unseeded generators out of game code, a
same-seed test, and session tapes (inputs + state hashes) on top of the
test harness's input recording (docs/TEST_HARNESS.md).
