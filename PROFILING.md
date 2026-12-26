# Profiling: where the time and the memory go

`khy::Profiler` ([khy/Profiler.h](../engine/include/khy/Profiler.h)) answers
"why is this frame slow" in three levels, from always-on to a file you open
in a viewer.

## Always on: the Performance panel

Application times **every module call** (`update`, `fixedUpdate`, `render`,
`compute`, `renderUi`, ...: all of them go through one function, so every
module and every game is covered with no work). The Performance panel (F1)
lists the eight slowest, each with its average and worst case over the last
120 frames, next to the CPU and GPU frame-time graphs. The cost is two clock
reads per call, about 4 microseconds a frame for a 20-module game.

From Lua: `profile.modules(8)` gives the same table, `profile.frame()` the
average and worst frame time over those frames, then the latest frame's
and the latest GPU frame's (nil until the GPU has timed one), so a script
can keep its own numbers, as the biomes comparison does. The panel also shows GPU time per pass and
allocations, below.

## A capture: a file for Perfetto

A capture records, until it ends:

- every **zone** from every thread (each module call, plus any
  `KHY_PROFILE_SCOPE` and `profile.push` you add), each thread on its own
  named track;
- **counters**, once a frame: GPU frame time, process memory, GPU memory;
- a mark for every frame, with its length.

It ends in one `.json` file in Chrome's trace format. Open it at
[ui.perfetto.dev](https://ui.perfetto.dev) (or `chrome://tracing`): zoom into
a slow frame, see which module and which thread, and read the counters above
the tracks. The same file holds a table of every zone (calls, total, average,
95th percentile, worst) under `khySummary`, and the log prints its top ten.
With `KHY_ALLOC_STATS=1` (or the Performance panel open) a capture also counts
heap allocations: the file's `khyAllocations` has the average and worst a frame
(count and KB, over the last 120 frames) and, per module call, who makes them,
and the log prints the same under the table.

Start one from:

| Where | How |
|---|---|
| The Performance panel | **Capture 5 s**, then the file's path is shown. **Stop and save** ends one early. |
| The command line | `KHY_PROFILE=trace.json ./game` records 600 frames; `KHY_PROFILE=trace.json:120` records 120; `KHY_PROFILE=trace.json:300@1200` records 300 from frame 1200, after the loading and the first-use hitches. |
| Which Lua file | While a capture runs, each script's time is a zone `lua script: <file>` (next to the modules, also in `profile.modules()`), so a long `Scripts.update` says which file it was spent in. |
| Lua | `profile.capture(seconds, path)` (path optional) returns the path; `profile.stop()` ends it now; `profile.active()`. |
| C++ | `Profiler::get().startCapture(options)`, `stopCapture()`. |

Slow frames now and then, not every frame: `python3 tools/benchmarks/frame_spikes.py trace.json`
sums each zone per frame and lists the zones that jump, how often and how far apart (a
fixed spacing is work on a timer), and the slowest frames with what filled them. On a
machine slower than the game (a cloud container), add `KHY_FIXED_DT=60` so timers land on
the same frames as at 60 fps.

Files from the panel and from Lua go to `profiles/profile-YYYYMMDD-HHMMSS.json`
in the game's user data folder. A capture keeps at most two million events
(the file says how many it dropped), so a long one can't fill the memory.

## Your own zones

```lua
profile.push("pathfinding")
-- ... the part you want to see
profile.pop()
```

shows up as `lua: pathfinding` on the main thread's track. A Lua zone is
also always timed like a module call (two clock reads), so the Performance
panel and `profile.modules()` list it too: `profile.modules(8, "last")`
orders by the latest frame, which is what to print when one frame was long
(the world builder's `HITCHES=1` does that). In C++:

```cpp
void Thing::update(const UpdateContext&) {
    KHY_PROFILE_SCOPE("Thing.update");
    // ...
}
```

Outside a capture a zone costs one relaxed atomic load; the name is looked up
once, the first time the line runs. `Profiler::get().counter(id, value)` adds a
value over time (the number of agents, say), and `setCounterSource` runs once
a frame while a capture is on.

## A number on your panel: Stopwatch

A zone shows up only in a capture. For a timing the game shows all the time,
such as "water step 1.2 ms" on a demo panel or "navmesh in 40 ms" in the log,
use `khy::Stopwatch` (`khy/Profiler.h`) and don't read a clock yourself:

```cpp
khy::Stopwatch sw;
m_fluid->step(dt);
const double fluidMs = sw.lapMs(); // and starts the next lap
m_block->step(dt, *m_fluid);
m_meltMs = m_meltMs * 0.9 + sw.lapMs() * 0.1;
```

What a stopwatch measures is for people to read. It must never change what
the game does, or two runs with the same inputs would differ
(docs/DETERMINISM.md). Keeping every such reading behind `Stopwatch` means
`tools/ci/check_determinism.py` only reports the clock reads that could.

## GPU time per pass

The renderer writes a timestamp pair around every engine pass (sun shadows,
point shadows, light clusters, decals, volumetric fog, refraction copy,
screen GI, reflections, shadow rays, contact shadows, post and overlay, the
developer UI) and around every module call that records GPU work
(`compute`, `computeEveryFrame`, `prepass`, `render`, `renderTranslucent`,
`renderOverlay`). They read back two frames later, so they cost no wait.

- The Performance panel has a **Passes, GPU** table: the slowest passes with
  their average and worst over 120 frames.
- A capture puts them on their own **GPU** track (category `gpu`), named
  `gpu: sun shadows`, `gpu: Water.render`, and so on, placed on the CPU clock
  from the moment the frame was submitted.
- Lua: `profile.gpu(8)` returns `{ {name=, avg=, max=, last=}, ... }` in ms.

Both timestamps of a zone are taken at the bottom of the pipe: a zone starts
when the work before it is done and ends when its own is, so zones add up to
the frame and a module that draws nothing shows about 0 ms. Module
`renderShadow` calls are not timed one by one (they run once per cascade and
light face); the shadow pass zones hold them. At most 384 zones a frame; past
that they are skipped. A GPU without timestamp support (see
`timestampPeriodNs`) shows none.

## What stalls the event pump

`events: system` is one call, `SDL_PumpEvents`, and inside it SDL runs the window system
(Wayland or X11, with libdecor and the input method), D-Bus, udev, the audio and camera
hot-plug checks and the tray. A clock round the call can't say which of them is slow, so
`khy::StallSampler` (`khy/StallSampler.h`) samples it: when the pump runs past a limit, a
helper thread takes stack samples of the main thread every 0.5 ms while it is still
inside, and counts them per stack. The frames name the library and function
(`libwayland-client.so.0 wl_display_dispatch_queue_pending+0x52`). Code inside the
program, SDL included (it is linked in), is named from the program's own symbol table
(read once from `/proc/self/exe` the first time it's needed):
`Wayland_PumpEvents+0x8c (demo)`. Only a stripped program shows `demo+0x1a2b3`, which
`addr2line -f -e demo 0x1a2b3` on an unstripped copy names (tools/benchmarks/stall_stacks.py
does that for reports).

- Editor: Performance panel, "What stalls the event pump": the limit (0 = off), how many
  pumps went over it, and the top stacks.
- Start up with it: `KHY_STALL_SAMPLE=1.5` (ms). The first 20 slow pumps are logged
  ("stall sampler: SDL_PumpEvents took 3.42 ms, 6 samples, 5 of them in: ..."), and a
  benchmark writes `stall_stacks` into its report.
- Off it costs nothing; on, a pump under the limit costs one wake of the helper thread.
  Linux only for now (a real-time signal and `backtrace()`).
- **Who else.** A pump stuck waiting (`pthread_cond_wait` inside `wl_display_read_events`:
  libwayland lets one thread read the connection only after every thread that announced a
  read has read) is waiting for another thread. So once per slow pump the helper also
  samples every other thread of the program and keeps the ones inside a library the main
  thread was stuck in (not libc or libstdc++): the log line ends "meanwhile thread
  'name' in: ...", the panel shows "Meanwhile, thread ...", and the report's stack has
  `meanwhile_thread`. The name is the thread's own (`/proc/self/task/<id>/comm`).
- PC result 7 Dec (Hyprland, RX 9070 XT, 45 demos at 1.5 ms): 37 of 53 samples were the pump
  in `wl_display_read_events` waiting like that, 9 libwayland polling, none D-Bus, udev,
  libdecor or audio; worst pumps about 5 ms (10.8 ms once). Present runs on the main thread,
  so the other reader is not the engine's present: the "who else" samples name it.

## Ranking the systems

"Which five systems cost the most?" needs every demo measured the same way
and the numbers put side by side. The benchmark report
(docs/BENCHMARKS.md) holds what that takes:

- `modules`: each module's CPU ms a frame, split per lifecycle call
  (`calls`: `update`, `fixedUpdate`, `render`...);
- `sections`: the engine's own CPU work outside module calls, timed like
  a module call (Application.cpp `KHY_ENGINE_SECTION`): `sky prepare`,
  `light probes`, `ground mist` (only while there is mist), `pass setup`
  (the passes' setup and the lighting buffers), `ray scene build`, `developer UI`. They also show in the
  Performance panel and a capture as `engine: <name>`. Two more show there but not in the
  report (it times them itself): `engine: begin frame (GPU and swapchain wait)` (the wait for
  this frame slot's GPU work and the next swapchain image: a long GPU frame, or a slow
  present, shows up here on the CPU side) and `engine: end frame (submit and present)`;
- `events: pads`, `events: pad lock`, `events: system`, `events: handling`: the frame's
  "events" stage in its parts; `pad lock` is the wait for SDL's joystick lock that the pad
  thread holds while it reads (taken and let go before the pump, so `system` is the window
  system alone, PF6d). The rest (Window::pollEvents, `PumpTimes`):
  `pads` is SDL reading every joystick and gamepad and looking for new ones
  (`SDL_UpdateJoysticks`; the engine turns SDL's own call inside the
  pump off with `SDL_HINT_AUTO_UPDATE_JOYSTICKS` so it is timed apart),
  the window system with D-Bus and udev (`SDL_PumpEvents`), and handing
  each event to the modules. A hitch in that stage names the part
  ("events took 14.2 ms, mostly pads ...") and, for handling, the
  slowest single event. With the pad thread on (docs/INPUT.md "The pad
  thread", the default on Linux) `events: pads` stays near 0: the update
  happens on that thread, and `KHY_PAD_THREAD=0` brings it back for A/B;
- `stall_stacks` (only with `KHY_STALL_SAMPLE`, see "What stalls the event pump"
  below): the stacks a slow `SDL_PumpEvents` was caught in, most sampled first;
- `gpu_passes`: the GPU ms a frame of every pass above ("GPU time per
  pass"), averaged over the measured frames.
- `parts`: pieces of one module's call, already inside that module's
  time (`BenchRecorder::addPart`; rank_systems.py doesn't count them
  again), each with its ms a frame as avg, p50, p95, p99 and max, so a
  module's spikes have a name. The FEMFX step gives `Physics: femfx
  handoff`, `components`, `implicit`, `contacts`, `wake`, `islands`,
  `solve`, `return` (AMD::FmGetSceneStepStageTimes: hand-over to a
  worker, fracture pieces, each awake mesh's implicit step, broad and
  narrow phase, woken islands, islands, the constraint solve, the waiting
  thread waking up) and the module's own `bridge`, `impacts`,
  `breakables`, `arming`, `once a second`; Jolt gives `Jolt: before
  step`, `characters`, `update`, `vehicles`. The same parts are capture
  zones (`Physics.femfx.solve`, `Jolt.update`, ...), and
  `KHY_PHYSICS_TIMING=1` logs them every 300 FEMFX steps with what was
  awake, the broad-phase pairs, islands, contacts and the steps over
  2 ms.
  Cloth and hair give `Cloth: solve`, `air`, `hair`, `setup`, `broad`,
  `search`, `narrow`, `untangle`, `after`, `corners` (docs/CLOTH.md
  "Where the time goes"; zones `Cloth.<part>` for all but `solve`), from `RigidBodyModule`
  and from a game with its own world (`RigidWorld::reportClothParts`);
  `KHY_CLOTH_TIMING=1` logs them every 60 updates.
  khy_demo gives its own parts (PF4, `KHY_SHOWCASE_PART` in
  `games/showcase/src/Parts.h`): `Showcase: lava step`, `carry`, `vehicles
  step`, `fuses`, `floating bodies` (fixedUpdate) and `batch crates`,
  `batch props`, `batch items`, `batch range`, `batch vehicles`,
  `nature`, `dummies and effects`, `weather and mist`, `lava mesh`, `hud`, `menus and
  actions`, `locomotion`, `animation`, `avatars`, `body IK`, `camera`,
  `local players` (update), each also a capture zone (`Showcase.lava
  step`, ...). `Showcase: lava, on its thread` is the lava station's
  step on its own thread: not main-thread time, and not inside the
  module's total.

`tools/benchmarks/profile.sh` runs the demos of `tools/benchmarks/profile_suite.yaml`
(the friends' suite plus the demos it leaves out), one per call, at a
pinned 1280x720 window, uncapped, with `KHY_FIXED_DT=60` so each frame
does one 60 Hz frame's fixed-step work. `tools/benchmarks/rank_systems.py` reads
the results and writes the ranking as Markdown.

Reading a profile against play (task 159b):

- Under `KHY_FIXED_DT` the benchmark's warm-up and measured length are seconds
  of the **game** (the report's `config.clock` says `"game"`, and
  `summary.game_seconds` how much was measured); frame times and fps are still
  wall time. So a 90 s run covers the same 90 s of the demo as a played
  `KHY_BENCHMARK=90`, however fast the machine draws. (Before, it counted wall
  seconds: walk_demo at 300 fps played 460 s of its 95 s tour and spent most of
  the run at the campfire, with its point-light shadows: the likely reason "record"
  was 25% dearer than in play; TEST-159b.md measures it.)
- Each harness frame still does a whole 60 Hz frame's fixed-step work, where a
  played frame at 380 fps does a sixth of one. "simulate" (and anything paid per
  fixed tick) is therefore higher per frame in a profile than in play, by design:
  it is what that work costs at 60 fps.
- `khy_benchmark` gives a run under `KHY_FIXED_DT` up to 4 times its game
  seconds on the wall (down to 15 fps) before calling it hung.

```bash
tools/benchmarks/profile.sh build/bin /tmp/prof showcase_walk     # one demo (repeat per id)
tools/benchmarks/profile.sh build/bin /tmp/prof --list            # the ids
python3 tools/benchmarks/rank_systems.py /tmp/prof --out PROFILE.md
```

A system's score is the larger of its CPU and GPU ms (they run at the
same time) in the demo where it is worst, as a share of the 16.7 ms frame
budget; the script's header says the rest. `PROFILE_CAPTURE=1` adds a
Perfetto capture of each demo (300 frames from frame 1200) for a closer
look at the winners.

## Waits for the whole GPU

`vkQueueWaitIdle` and `vkDeviceWaitIdle` stop the CPU until the GPU has
finished everything queued, up to a whole GPU frame. While loading that is
fine; in a running frame it is a stall on the CPU's clock, and with vsync
on a missed frame even when the GPU itself is fast. Every such wait in the
engine goes through `khy::waitQueueIdle` / `khy::waitDeviceIdle`
(engine/src/QueueWait.h), which counts it under the caller's file and line:

- the log says `frame N waited for the whole GPU queue at <file:line>`
  once per place, and at the end of the run
  `GPU queue waits after the first frame: <count> (<ms>): <place> xN (ms, frames a-b), ...`;
- the Performance panel and a capture show `engine: GPU queue waits`;
- a benchmark report has the section `GPU queue waits`, and a frame that
  waited names the place in its events (so a hitch says so).

A game that runs well has none after its first frames. To upload in a
running frame, record the copy into the frame's commands and retire the
staging buffer (`khy::Texture`'s `HalfFloatSkyMips` constructor with a
command buffer, as `SkyRenderer::recordUploads` does for the day/night
clock's reflection maps).

## Allocations

The engine replaces the global `operator new` and `operator delete`
(engine/src/Profiler.cpp), so every C++ allocation in the program can be
counted. Counting is on only while the Performance panel is open, a capture
runs, or `KHY_ALLOC_STATS=1` is set; off, an allocation costs one relaxed
atomic load more (measured: 200 000 new/delete pairs, about 2 ms off and 4 ms
on, see the test `Profiler.CountingCostsLittle`).

- The panel's **Allocations** section: allocations and KB a frame (all
  threads), and the modules that allocate most on the main thread.
- A capture adds the counters `allocations / frame` and
  `allocated KB / frame`.
- Lua: `profile.allocations(true)` turns counting on (`false` off, no
  argument leaves it), and returns this frame's `{count=, bytes=, worst=}`
  plus a table of modules `{ {name=, count=, bytes=}, ... }`.
- C++: `khy::alloc::thisThread()` and `khy::alloc::total()` for your own
  before/after checks.

Only allocations are counted, not frees: a block made before counting began
would make a "live bytes" number lie. The process memory counter shows what
stays. Lua's own allocator, Vulkan memory (VMA) and C `malloc` calls in
libraries are not C++ `new`, so they are not in these numbers; the GPU memory
counter covers VMA.

### Lua: vectors handed to scripts (row 114)

Every `Vec` the engine hands a script (a position, a velocity) is a small Lua table. `KHY_LUA_VECTOR_STATS=1`
(development builds) logs every 120 updates how many it handed over a frame, and the Lua heap:
"lua vectors: N a frame over the last 120 updates (...), Lua heap K KB". `KHY_LUA_VECTOR_STATS=where` adds the five
Lua lines that asked for the most since the start. Counting costs one relaxed atomic add a vector (the per-line count
only with `=where`). In 7 Dec's measure KD used about 104 a frame (0.045 ms at most); tables only start to matter at
about 1000 a frame in steady play.

`KHY_LUA_SLOW_MS=2` (development builds) logs every update whose scripts took longer than 2 ms, with the scripts the
time went to, so a one-frame Lua spike in a capture (`Scripts.update`) can be traced to its script.

## Jolt's zones (`KHY_JOLT_PROFILE`)

A normal build times the physics as one zone (`Jolt.update`). To see inside it, phase by phase, configure a
separate build with `-DKHY_JOLT_PROFILE=ON`: Jolt is then built with its profiler on and every `JPH_PROFILE` scope
lands in a capture as a zone named `jolt: <name>`, on whichever of Jolt's job threads ran it (finding collisions,
the broad phase, the contact and constraint solves, islands, sleeping). Kontact's own contact generation shows as
`jolt: kontact map vs map`, `... map vs box`, `... map vs hull`, `... map vs sphere` and `... map as hull`
(`engine/src/backends/jolt/JoltDistanceMap.cpp`). The bridge is `engine/src/backends/jolt/JoltProfile.cpp`.

The zones cost time themselves (a few hundred per step in a busy scene), so compare phases within one such build,
never its totals against a normal build. Off by default; it is for measuring, not for shipping (G361).

Jolt's job threads run zones side by side, so a zone's total is thread time, not wall time; divide by the calls of
`Jolt.update` for "ms a step". The soft-body zones (edge, skin and LRA constraints) come once per cloth per
iteration and fill a capture fast: a 20 s raid makes ~23 million events, past the cap (the summary names the
dropped count). `physics_theory --raid` takes `KHY_PROFILE=<file.json>` too (the whole raid, no frames) and
`KHY_RAID_WAY=<0..3>` for one way.

## Tracy: a live view (development builds)

[Tracy](https://github.com/wolfpld/tracy) (BSD-3, client vendored in
third_party/tracy, v0.15.1) is a second view of the same data while the game
runs. Build with `-DKHY_ENABLE_TRACY=ON`, start the game, and connect Tracy's
own viewer, version 0.15.1 (client and viewer must match), to localhost.

What it gets:

- every module call and every `KHY_PROFILE_SCOPE` / `profile.push` zone, on
  the thread that ran it;
- a frame mark every frame;
- plots: `frame ms`, `allocations / frame` while counting is on, and one plot
  per GPU pass (`gpu: sun shadows`, ...) from the renderer's timestamps.

It is built with `TRACY_ON_DEMAND` (nothing is collected until a viewer
connects) and `TRACY_ONLY_LOCALHOST`. The option is off by default, and the
build stops if it is on together with `KHY_SHIPPING`: a shipped game never
opens Tracy's port. Without the option the hooks are `if constexpr` branches
that compile to nothing.

No CI job builds with the option on, so after a Tracy update check by hand:
build with it on, connect the viewer (or `tracy-capture`, built from the same
Tracy tag) and see that zones arrive, not only frames. Tracy 0.15 added a
connection number to every zone handle; a handle that does not carry it
compiles (as a warning) and connects, and every zone is silently dropped.

Not sent to Tracy: its own GPU timeline (it needs a second query pool; the
plots and our Perfetto GPU track cover it) and per-pointer memory events (our
allocation counts are per frame, not per block).

Tested in `tests/test_profiler.cpp` (nesting, valid JSON, threads, limits,
the rolling window, the GPU track, allocation counting per thread, aligned
and array allocations, the allocation counters in a capture, the cost of
counting).

## What one part of the lighting costs on a device: `KHY_LITE_DEBUG`

A phone is bound by the per-pixel cost of the lit shaders. `KHY_LITE_DEBUG=<bits>` leaves parts of that lighting out of every
lit shader (a fragment specialization constant, id 253, `kLite` in `engine/shaders/lighting_ubo.glsl`), so one capture per bit
shows what that part costs on the device. 0 or unset: everything on, the normal picture. The pictures change, so this is for
measuring, not a setting.

| Bit | Leaves out |
|---|---|
| 1 | specular anti-aliasing (the derivative kernel) |
| 2 | cloud shadows |
| 4 | contact and ray shadow lookups |
| 8 | decals and weather |
| 16 | the many-lights loop |
| 32 | the sky reflection (the prefiltered map; the flat ambient stands in) |
| 64 | fog |
| 128 | baked light probes (the sky's ambient alone) |

Add bits together (`KHY_LITE_DEBUG=255` leaves them all out). A part that is off in the scene anyway (cloud shadows on a phone
profile) changes nothing: the pictures show which. Not on the GL tier (no specialization constants there).
