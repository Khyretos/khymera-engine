# timeline

Cutscenes and sequences - keyframe tracks, events, markers, clips on a clock.

Timelines (khy/Timeline.h, docs/TIMELINE.md): a clock you can play, pause, scrub and reverse,
with tracks of keyframes for any property, events and markers at times, spans that are on for a
while, animation clips and nested timelines. Values go to the functions you bind; the hooks
TimelineEvent, TimelineMarker, TimelineActive, TimelineClip, TimelineDone and TimelineLoop
follow it. A script's timelines go when it is unloaded; 256 at most.


## timeline.bind(tl, target, property?, fn)

Gives a target's values (or one property's) to a function as the timeline plays.

fn(property, value): a number, a Vec, a quaternion {x, y, z, w} or a colour {r, g, b, a}. Binding again replaces it.
- `tl` (integer): The timeline
- `target` (string): A track's target
- `property` (string, optional): Only this property
- `fn` (function): fn(property, value)

```lua
timeline.bind(door, "hero", "position", function(_, pos) models.move(hero, pos) end)
```

## timeline.count() -> n

How many timelines exist now, every script's.

256 at most.
- returns `n` (integer): Timelines

## timeline.create(spec) -> tl

Builds a timeline from tracks, events, markers, spans, clips and subs; returns its id.

See docs/TIMELINE.md for every field. A mistake names its path ("tracks[0].keys[0]: needs t"). 256 timelines at most.
- `spec` (table): The timeline
- returns `tl` (integer): The timeline

```lua
local door = timeline.create{duration = 6, tracks = {{target = "door", property = "height", keys = {{t = 0, v = 0, ease = "smooth"}, {t = 2, v = 3}}}}}
```

## timeline.destroy(tl)

Removes a timeline and its bound functions.

Not from inside its own callbacks.
- `tl` (integer): The timeline

## timeline.duration(tl) -> seconds

How long the timeline is, in seconds.

One pass, without loops.
- `tl` (integer): The timeline
- returns `seconds` (number): Its length

## timeline.exists(tl) -> exists

True when the id is a timeline that still exists.

False after timeline.destroy or when its script reloaded.
- `tl` (integer): The timeline
- returns `exists` (boolean): It exists

## timeline.finished(tl) -> finished

True once a "once" timeline has reached its end.

The TimelineDone hook ran.
- `tl` (integer): The timeline
- returns `finished` (boolean): It is over

## timeline.json(tl) -> text

The timeline as JSON text (to save, or to show in the editor).

timeline.load reads it back.
- `tl` (integer): The timeline
- returns `text` (string): JSON

## timeline.load(file) -> tl, reason

Builds a timeline from a JSON file in the game's folder; returns its id, or nil and why.

The same fields as timeline.create.
- `file` (string): "cutscenes/intro.json"
- returns `tl` (integer|nil): The timeline
- returns `reason` (string|nil): Can't open it, not JSON, or what is wrong

## timeline.loops(tl) -> n

How many times the timeline has looped (or ping-ponged).

0 on its first pass.
- `tl` (integer): The timeline
- returns `n` (integer): Loops

## timeline.pause(tl)

Pauses a timeline where it is.

timeline.resume goes on.
- `tl` (integer): The timeline

## timeline.play(tl, opts?)

Plays a timeline (from a time, at a speed, wrapping); a finished one starts over.

The options change the timeline's speed and wrap from now on.
- `tl` (integer): The timeline
- `opts` (table, optional): How

```lua
timeline.play(door, {speed = 2})
```

## timeline.playing(tl) -> playing

True while the timeline plays.

False when paused, stopped or finished.
- `tl` (integer): The timeline
- returns `playing` (boolean): It plays

## timeline.resume(tl)

Plays a paused timeline on from where it is.

Like play without starting over.
- `tl` (integer): The timeline

## timeline.seek(tl, seconds, fireEvents?)

Jumps to a time; every value is re-sent (events only when asked, and forwards).

For scrubbing in an editor or skipping a cutscene.
- `tl` (integer): The timeline
- `seconds` (number): The time
- `fireEvents` (boolean, optional): Default false

## timeline.seekToMarker(tl, marker, fireEvents?) -> found

Jumps to a named marker; false if there is none.

As timeline.seek.
- `tl` (integer): The timeline
- `marker` (string): The marker's name
- `fireEvents` (boolean, optional): Default false
- returns `found` (boolean): There is such a marker

```lua
timeline.seekToMarker(intro, "act2")
```

## timeline.speed(tl, speed?) -> speed

Reads or sets a timeline's speed; negative plays backwards.

1 is normal speed.
- `tl` (integer): The timeline
- `speed` (number, optional): Omit to read
- returns `speed` (number): Only when reading

## timeline.stop(tl)

Stops a timeline; spans and clips that were on end.

The TimelineActive and TimelineClip hooks hear of it.
- `tl` (integer): The timeline

## timeline.time(tl) -> seconds

Where the timeline is, in seconds.

Within one loop.
- `tl` (integer): The timeline
- returns `seconds` (number): The time

## timeline.unbind(tl, target, property?)

Removes the function bound to a target (or one of its properties).

Values for it are dropped from then on.
- `tl` (integer): The timeline
- `target` (string): The target
- `property` (string, optional): The property

## timeline.walkOut(spec) -> tl

Builds a lobby walk-out (get up, stretch, cheer, out of the door) as a timeline.

khy/WalkOut.h. Each actor gets clips (getUp, stretch, cheer, then walk looping) and tracks "<name>" "position" (vec3) and "yaw" (degrees, 0 = +z) from its spot along via to the door and beyond metres out of it, each next actor stagger seconds later. Events: "line" (data = the line) after the first stretch, "light" as the first one reaches the door, "out" at the end. Bind the tracks and play it like any timeline; it opens in the Timeline panel.
- `spec` (table): {actors = {{name=, from=Vec, yaw=}}, door = Vec, out = Vec, via = {Vec, ...}, clips = {getUp=, stretch=, cheer=, walk=}, seconds = {getUp=, stretch=, cheer=}, speed = 1.4, stagger = 0.5, beyond = 3, heights = false, line = "Yeah, let's go!"}; heights = true: via and door keep their own heights (down stairs or a ladder), otherwise each actor stays at its own height
- returns `tl` (integer): The timeline

```lua
local tl = timeline.walkOut{actors = {{name = "p1", from = Vec(0, 0, 1)}}, door = Vec(4, 0, 2), out = Vec(1, 0, 0), clips = {stretch = "Idle_Stretch", walk = "Walk_Loop"}, line = "Yeah, let's go!"}
```
