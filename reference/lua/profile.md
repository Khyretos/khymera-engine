# profile

Profiling - frame times, the slowest modules and GPU passes, allocations, trace captures.

The profiler (khy/Profiler.h, docs/PROFILING.md). Read where the frame's time goes (CPU by
module, GPU by pass, averages over the last 120 frames, in milliseconds), mark your own script's
zones, and record a trace that Perfetto (ui.perfetto.dev) opens. At 60 fps a frame has 16.7 ms.


## profile.active() -> active

True while a capture is recording.

Between profile.capture and its end.
- returns `active` (boolean): Recording

## profile.allocations(on?) -> frame, modules

Memory allocations per frame ({count, bytes, worst}) and the modules that make most.

Counting costs a little, so it is off until profile.allocations(true). Averages over 120
frames; the second result lists up to 16 modules as {name, count, bytes}.

- `on` (boolean, optional): Turn counting on or off
- returns `frame` (table): {count, bytes, worst}
- returns `modules` (table[]): {name, count, bytes} each

## profile.capture(seconds?, path?) -> path, reason

Records a trace (5 s) that Perfetto opens; returns its path, or nil and why.

Zones, frame times, GPU time and memory. The file is written when it ends (or profile.stop).
- `seconds` (number, optional): 0..600 (default 5)
- `path` (string, optional): Where to write it (default a new file)
- returns `path` (string|nil): The trace file
- returns `reason` (string|nil): Why not

## profile.frame() -> avg, worst, last, gpu

Frame times in ms - the average and worst of 120 frames, the last one, and the GPU's.

The GPU frame comes a few frames late and is nil until the GPU has timed one.
- returns `avg` (number): Average ms over 120 frames
- returns `worst` (number): Worst ms
- returns `last` (number): The last frame's ms
- returns `gpu` (number|nil): The GPU's ms, or nil

```lua
local avg, worst = profile.frame()
ui.text(hud, "fps", string.format("%.1f ms (worst %.1f)", avg, worst))
```

## profile.gpu(limit?) -> list

The slowest GPU passes, slowest first ({name, avg, max, last} in ms).

Over the last 120 frames; empty where the GPU can't time passes. limit is 1..64.
- `limit` (integer, optional): How many (default 8)
- returns `list` (table[]): {name = "Water.render", avg, max, last} each

## profile.modules(limit?, order?) -> list

The slowest engine modules' CPU time, slowest first ({name, avg, max, last} in ms).

Over the last 120 frames. limit is 1..64 (8 by default). The list also has the engine's own
parts ("engine: sky prepare") and your profile.push zones ("lua: name"). Ordered by the
average, or with "last" by the latest frame: what made a long frame long.

- `limit` (integer, optional): How many (default 8)
- `order` (string, optional): "avg" (default) or "last"
- returns `list` (table[]): {name = "Physics.update", avg, max, last} each

```lua
local _, _, last = profile.frame()
if last > 33 then
  for _, m in ipairs(profile.modules(5, "last")) do khy.log(m.name .. " " .. m.last) end
end
```

## profile.pop()

Closes the zone the last profile.push opened.

Every push needs its pop in the same frame.

## profile.push(name)

Opens a named zone round part of your script, shown in a capture next to the engine's.

Close it with profile.pop. Zones nest, 64 deep at most; shown as "lua- name". Always timed
(two clock reads): profile.modules and the Performance panel list it as "lua: name", so a
long Scripts.update frame says which part of your script it was.

- `name` (string): The zone's name

```lua
profile.push("pathfinding")
-- the slow part
profile.pop()
```

## profile.stop() -> path, reason

Ends a capture now and saves it; returns the path, or nil and why.

Without a capture running there is nothing to save.
- returns `path` (string|nil): The trace file
- returns `reason` (string|nil): Why not
