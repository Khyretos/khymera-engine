# Determinism: runs you can repeat

A game made with Khymera should run the same way twice when it gets the same
inputs. That's what makes a bug report reproducible, a replay exact, a test
trustworthy, and a server able to check a player's run by playing it again
(docs/ANTI_CHEAT.md).

The rule, after Casey Muratori: **game code takes no entropy from anywhere
the engine didn't hand it.** No clock, no `std::random_device`, no
generator seeded by the time. Time comes from the engine's tick
(`FixedUpdateContext`), randomness from the engine's seed.

## The session seed

The engine picks one seed per run (`khy/Random.h`):

- `KHY_SEED=12345` sets it (decimal or `0x` hex; developer builds only).
- Otherwise it is fresh entropy from the operating system, so every
  playthrough still differs.
- Either way the log prints it at startup:
  `Session seed 1234... (KHY_SEED=1234... repeats this run)`.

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
`khy::Rng rng(ctx.tickSeed)` for a one-off random choice. A seed made from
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

The order `pairs()` walks a table with string keys follows the same seed
since Lua 5.5 (the engine hands Lua the seed for its string hashing; Lua 5.4
made one up from the clock). Same seed, same order. It is still not an order
to build a simulation on: a different seed, or keys that are tables or
userdata, change it. Where the order matters, keep a list or sort the keys.

## C++: khy::Rng

`khy::Rng` (PCG32) is the generator for simulation code. It gives the same
numbers on every platform and compiler, which `std::mt19937` with `std::`
distributions doesn't, and it copies, saves and loads, so a rewind or a
replay draws the same numbers again.

```cpp
khy::Rng loot = khy::Rng::named("loot");   // derived from the session seed
if (loot.chance(0.1f)) dropRare();
int damage = loot.range(3, 8);             // both ends included
float t = loot.unit();                     // [0, 1)
khy::Rng::State s = loot.save();           // ... loot.load(s)
```

The party game, the flying demo's Random island and the character creator
took their seeds from the clock; they now derive them from the session seed.

## Replays

Every session is recorded as it plays (ENG-F54): the session seed, each
frame's time step and the input (keyboard, mouse, text, touch; the same
tape as the test harness, docs/TEST_HARNESS.md). It costs a few hundred KB
an hour. Save it, then watch it again from the start of a run:

```lua
replay.save("best_lap")          -- replays/best_lap.khyreplay; nil + reason when it can't write
replay.playing()                 -- true while a replay plays (hide the HUD, show "REPLAY")
replay.frame()                   -- frames run this session
replay.record(false)             -- stop recording (and drop what was recorded)
```

```cpp
app.playReplay("replays/best_lap.khyreplay");   // before app.run(); KHY_REPLAY=file in developer builds
```

The replay sets the session seed before the game starts, then runs the
recorded time steps with the recorded input; when it ends the player takes
over. Checked on starter_game: a 7 s run recorded in real time (uneven
frame times) and played back gives a bit-identical picture at frame 250.

Gamepads, HOTAS sticks, wheels and pedals are read by polling, not from
events, so `khy::InputDevices` writes their changes into the tape
itself: every frame, each button, axis or hat that changed becomes a line
`<frame> pad <device ref> <what> <index> <value> <1: gamepad>` (axes at
full float precision: a replay must read exactly what the game read).
While a tape plays, the real pads read zero and the tape sets the devices
by their stable `ref`, on a stand-in when this machine doesn't have that
stick, so a HOTAS run plays back on a laptop. A stick resting still costs
nothing; one moving costs a line per changed axis per frame.

Limits: the same build and the same game data (a replay is input, not
video). Online games record what arrives over the network too ("Online
games" below).

## Session tapes: a replay that proves itself

A replay also records, once a second (every 60 ticks), a hash of each
module's simulation state: `Module::stateHash()`. The physics module
already hashes every moving body bit for bit (`RigidWorld::stateHash`).
Playing the replay back computes the hashes again and compares them. The
first one that differs is logged once, naming the tick and the module:

```
the replay differs from the recording at tick 840 in RigidBodies (...)
```

That tick is where to look: between it and the check before it,
something read a clock, a random number or data the recording didn't
have. `app.replayDivergence()` and Lua's `replay.diverged()` (nil, or
`{tick, module}`) give the same answer to code.

Give your own module a hash and it is checked too:

```cpp
uint64_t stateHash() const override {
    uint64_t h = khy::hash64("Horde", 5);
    for (const Foe& f : m_foes) h = khy::hash64(&f.sim, sizeof f.sim, h); // only what the simulation keeps
    return h;
}
```

One choice in the frame loop used the real clock: when a tick ran slower
than real time, the loop dropped the rest of that frame's catch-up. The
replay now records those ticks (`cut` lines) and plays the choice back,
so a replay on a slower or faster machine runs the same ticks.

A record-and-check run from a script (developer builds):

```sh
KHY_REPLAY_SAVE=run.khyreplay ./games/sandbox              # play, quit: the replay is saved
KHY_REPLAY=run.khyreplay ./games/sandbox                   # plays it back; the log ends with
                                                     # "replay result: N of N ... all matched"
```

This is the base for checking a player's run on a server: run their
replay headless and compare the hashes (docs/ANTI_CHEAT.md, the
anticheat plan). Same build and same data, as for every replay.

The 2D rigid bodies (`twod.rigid`, Box2D) go one step further: they give
the same numbers on every CPU, compiler and system, not only on the same
build. Box2D is written for that (its own sine and cosine, no fused
multiply-add), and since v3.2 that includes its two contact solvers: 8
contacts at a time on a CPU with AVX2, 4 at a time elsewhere, picked when
the program starts, the same result bit for bit. Two tests hold it to
that: `RigidWorld2D.TheWideAndTheNarrowSolverAgree` runs one world on
both solvers, and `RigidWorld2D.APinnedWorldHashesTheSameOnEveryMachine`
compares a pile with joints against one number that every build machine
must reach. `RigidWorld2D` hands Box2D its joint frames as a cosine and
sine taken from the bodies, never through `atan2` or `cos`, so no maths
library gets to round them its own way.

## Verifying a run

A game claims its results on the replay, and a verifier plays the replay
back and accepts the run only when the replay earns those results again.
This is how a leaderboard can trust a time without trusting the player's
machine (Trackmania does the same with its ghosts).

```cpp
m_app->claimReplay("finish.s0", fmt::format("{:.3f}", finishTime)); // C++
```

```lua
replay.claim("score", 1200)   -- true, or false and the reason
```

- A key is 1 to 32 characters of `a-z 0-9 _ - .`. A value is a number,
  string or boolean, at most 200 characters. A replay holds at most 256
  claims. The racing game claims `finish.s<seat>` and `best_lap.s<seat>`.
- Claims are recorded with the frame they were made on, as
  `claim <frame> <key> <value>` lines. When the replay plays, the same
  call is checked against the recording instead.
- Claim only from the simulation (a fixed tick), never from a menu or a
  timer, so the replay makes the same claim on the same frame.
- While a replay or a test tape plays, the game hears only the tape. Real
  keys, mouse moves, touches and focus changes are dropped as SDL queues
  them, so moving the mouse over the window or switching windows can't
  change the run. A window losing focus lets go of held keys, so it is
  recorded on the tape (`focuslost`) and played back on the same frame.
- Inputs that the simulation ignores can't fail a verify. With
  `KHY_RACE_AUTOPILOT=1` the CPU drives, so an edited keyboard tape still
  verifies; the state checks only catch inputs that change the game.

```sh
KHY_REPLAY=run.khyreplay KHY_REPLAY_VERIFY=verdict.json ./games/racing
```

Verify mode plays the replay as fast as it can (no frame cap, no vsync, and
only one frame in 60 drawn), quits at its end or at the first
divergence, and writes a JSON verdict. A run is **verified** only when all of these hold:

1. the replay played to its last frame;
2. the recording holds state checks (a replay of only a menu has none,
   and is not verified), every one was compared, and none differed;
3. every claim was made again with the same value, and no claim appeared
   that the recording does not have.

Anything else lists its problems in the verdict, for example
`frame 5544: the game claimed finish.s0 = 95.102, the recording says finish.s0 = 92.418 at frame 5544`.

This is the engine side. The server side (a job queue that verifies
uploaded runs, a leaderboard that only takes verified ones) is planned
in docs/ANTI_CHEAT.md.

## Online games

Online, the other players' moves, the host's snapshots and every event come
over the network, and they are not this machine's input. So an online
session's replay also records everything the session received: between
the game's networking and the encrypted connection sits a
`khy::net::TapeTransport` (khy/net/TapeTransport.h) that writes down, as
`data <frame> net ...` lines in the replay, what each poll of the
connection gave (after decryption), who connected and left, and what
hosting and connecting answered. Join codes and the matchmaker's choices
are recorded the same way, and so is `KHY_NET`.

Playing the replay, hosting and joining don't open a socket: the same
transport answers from the recording, on the same polls, and what the
game sends goes nowhere. The other players play exactly as they did, the
state checks compare and the claims are made again, so a replay of an
online race verifies like any other (`KHY_REPLAY_VERIFY`). Nobody else has
to be online.

```sh
KHY_NET=join:192.168.1.20 KHY_REPLAY_SAVE=race.khyreplay ./games/racing   # race online, quit
KHY_REPLAY=race.khyreplay KHY_REPLAY_VERIFY=verdict.json ./games/racing   # alone, no network
```

It works for both kinds of online game:

- **NetModule** games (a host and guests: racing, the party games, Climb
  Race): host or guest, the recording is made with no change to the game.
- **Rollback** games (`khy::net::RollbackOnline`, games/rollback_fight):
  set `config.tape = khy::net::replayTapeIo(app)` (khy/net/ReplayTape.h).
  The host's match seed is recorded too.

What makes it repeatable:

- The network's clock is the frames' time (`Application::replayTime()`),
  not the wall clock, so interpolation, snapshots and timeouts run the
  same in the replay.
- A replay holds no addresses: it may be shared, and the game never needs
  them back.
- A replay that asks for something the recording doesn't hold where it
  asks (it hosts where the recording joined) logs `online replay: ...`
  once; the state checks then name where it went wrong.

Cost: what arrived, in base64. Measured: a guest in a four-car online
race records about 80 KB a minute (the host's snapshots), the host about
35 KB, a Rollback Fight match about 60 KB; a few MB an hour.

Run a replay with the same game settings it was recorded with
(`KHY_RACE_*`, `KHY_RBF*`), as for every replay; `KHY_NET` comes from the
recording.

Any module can record data of its own the same way:
`app.recordReplayData(stream, line)` while recording, `app.replayData(stream)`
/ `app.takeReplayData(stream)` while a replay plays.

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
  the same seed into different numbers. Use `khy::Rng`.
- **measures**: a clock read that only times work for display or logs.
  These are fine. They are listed so they can move to profiler scopes later.

The engine's own infrastructure (the frame loop, the profiler, networking,
logs, crash reports, secure random bytes) is accepted by path in the
script. CI fails on any entropy, clock or generator finding
(`--strict`). All three are at zero.

For an effect that only has to look alive, such as a camera shake or a
blinking hint, use `app.frameTime()`. Live it is the real time, and in a
replay it is the recorded time, so the replay looks the same too.

## What's next

Tracked in the data and anticheat plan: `stateHash()` for more modules
(today the physics world and the modules that opt in), and the server
side of verified runs: a verify queue and leaderboards that only take
verified scores.
