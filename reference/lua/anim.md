# anim

Animation played from code - clips with fades, layers, mixers (blend spaces) and events.

The animation player (khy/AnimPlayer.h, docs/ANIMATION_PLAYER.md), in the style of Unity's
Animancer: play a clip by name with a fade, on layers with bone masks (upper body waving
while the legs walk), blend clips with mixers that follow parameters (speed, direction), and
get the AnimEvent hook at named points. Works on skinned model instances the script spawned.
A state is a clip, transition or mixer the player knows, by its key (name) or id.


## anim.event(inst, state, at, name?)

Fires the AnimEvent hook when a state passes a point (0..1); nil clears them.

anim.event(inst, state, "end", t) moves where the "end" event sits (default 1).
- `inst` (InstanceId): The model
- `state` (string|integer): Its name or id
- `at` (number|string|nil): 0..1, "end", or nil to clear
- `name` (string|number, optional): The event's name (or the end's time)

```lua
anim.event(hero, "Walk", 0.25, "footstep")
```

## anim.extractRootMotion(model, bone?)

Takes the root's walk out of every clip, so they play in place (see rootMotion).

The root bone's horizontal travel; bone left out is the model's first bone.
- `model` (ModelId): A loaded model
- `bone` (string, optional): The root bone

## anim.feetAboveFloor(inst, on?) -> on

Whether this character's feet are kept above the floor (on for all); false turns it off.

A blend of two clips (a speed mixer, a crossfade, a motion matching jump) can bend a leg for a moment so a toe or heel goes under the ground, though neither clip does. The engine raises the hips just enough that no ankle or ball goes lower than the model's clips ever put it (task 46d-e). Turn it off for a character that hangs from a ledge, swims or places its own feet.
- `inst` (InstanceId): The model
- `on` (boolean, optional): true or false; left out, only asks
- returns `on` (boolean): Whether it is on now

## anim.get(inst, name) -> value

A parameter's value now (as eased).

0 for one never set.
- `inst` (InstanceId): The model
- `name` (string): The parameter
- returns `value` (number): Its value

## anim.inertialize(inst, on?, halfLife?) -> on, halfLife

Turns inertialization on or off for every play() that doesn't say; returns on, halfLife.

Inertialization switches to the new clip at once and covers the jump with an offset that
dies out on a spring, so the body keeps its momentum instead of two clips swimming through
each other in a cross-fade (khy/Inertialization.h, docs/ANIMATION_PLAYER.md). Off by default.
halfLife is the seconds for the offset to halve; 0.08 to 0.15 suits a person.

- `inst` (InstanceId): A skinned model this script spawned
- `on` (boolean, optional): On or off; nil keeps it
- `halfLife` (number, optional): Seconds, 0.01 to 2
- returns `on` (boolean): On now
- returns `halfLife` (number): The half-life now

```lua
anim.inertialize(hero, true, 0.1)
```

## anim.layer(inst, n, opts?) -> info

Sets a layer's weight, bone mask, additive and speed; with no table, reads it.

A mask lists the bones whose part of the body the layer moves ({"spine_01"} for the upper
body); mask = false lets it move every bone again. Additive layers add on top (a breathing
or hit shake); fromRest makes them relative to the rest pose. Reading gives {weight,
additive, current}.

- `inst` (InstanceId): The model
- `n` (integer): The layer, 0..31
- `opts` (table, optional): What to change; omit to read
- returns `info` (table|nil): {weight, additive, current} when reading

```lua
anim.layer(hero, 1, {weight = 1, fade = 0.2, mask = {"spine_01"}})
```

## anim.match(inst, opts) -> frames

Plays the model by motion matching over some clips; returns the frames it can pick.

Motion matching (docs/MOTION_MATCHING.md, khy/MotionMatching.h): every frame of the clips is
described by where the feet are, how fast feet and hips move and where the character will be
and face a third, two thirds and one second later. A few times a second the frame nearest to
the pose now plus the path asked for (anim.matchGoal) is picked and played from; each jump is
covered by inertialization. Run anim.extractRootMotion on the model first and move the body by
anim.rootMotion. weights: how much each part counts (default feet 0.75, foot and hip speed 1, path 2, facing 1.5).

- `inst` (InstanceId): A skinned model this script spawned
- `opts` (table): The clips and settings
- returns `frames` (integer): Frames in its database

```lua
anim.extractRootMotion(man)
anim.match(hero, { clips = { "Idle_Loop", "Walk_Loop", "Jog_Fwd_Loop", "Sprint_Loop" } })
```

## anim.matchGoal(inst, velocity, facing?)

Tells anim.match where the player wants to go (world velocity) and which way to face.

Call it every frame. facing left out = along the velocity once it moves.
- `inst` (InstanceId): A model playing anim.match
- `velocity` (Vec): Metres per second, in the world
- `facing` (Vec, optional): The way to face, in the world

```lua
local x, y = input.axis("move")
anim.matchGoal(hero, Vec(x, 0, -y) * 3)
```

## anim.matchInfo(inst) -> info

What anim.match plays now - clip, time, cost, jumps, searches, frames, lift; nil if none.

cost is how far the last search's pick was from what was asked (0 is a perfect fit); lift is how far the body was raised last frame so no foot went under the floor (m, see feetAboveFloor).
- `inst` (InstanceId): The model
- returns `info` (table|nil): {clip, time, cost, jumps, searches, frames, lift}

## anim.mixer(inst, name, opts) -> state

Makes a blend of clips that follows parameters (walk to run by speed); returns its id.

kind: linear (one parameter, children {{"Idle", 0}, {"Walk", 1.4}, {"Run", 4}}), 2d or
cartesian (two, children {{"Idle", 0, 0}, {"Walk", 0, 1.4}}), or manual (anim.weight sets each
child). A child can be another mixer. param names the parameter (paramY the second, default
param .. "Y"). Play it with anim.play(inst, name).

- `inst` (InstanceId): The model
- `name` (string): The mixer's name
- `opts` (table): The blend
- returns `state` (integer): The mixer's state id

```lua
anim.mixer(hero, "move", {param = "speed", children = {{"Idle", 0}, {"Walk", 1.4}, {"Run", 4}}})
anim.play(hero, "move", 0.2)
```

## anim.play(inst, what, how?) -> state

Plays a clip, transition or mixer, fading from what played; returns its state id.

A part of a clip's name is enough ("Walk" finds "Walk_Loop"). The third argument is a fade
in seconds or a table. mode: fixedSpeed (default), fixedDuration, fromStart (restart; a
copy fades out so a second punch never pops), normalizedSpeed, normalizedDuration,
normalizedFromStart (fade as a fraction of the clip). curve: linear, smooth, easeIn, easeOut.

- `inst` (InstanceId): A skinned model this script spawned
- `what` (string|integer): A clip name, transition, mixer, or state id
- `how` (number|table, optional): The fade in seconds, or the options
- returns `state` (integer): The state's id

```lua
anim.play(hero, "Jump_Start", {fade = 0.1, mode = "fromStart", loop = false})
```

## anim.rootMotion(inst) -> moved

How far the clips moved the character during the last frame, in the world.

Zero unless anim.extractRootMotion ran for the model. Move the character's body by it.
- `inst` (InstanceId): The model
- returns `moved` (Vec): Metres, this frame

## anim.set(inst, name, value, rate?)

Sets a parameter mixers follow; with a rate, eases toward it.

The rate is per second, exponential (12 gets there in about a fifth of a second).
- `inst` (InstanceId): The model
- `name` (string): The parameter: "speed"
- `value` (number): Its value
- `rate` (number, optional): Ease rate; omit to jump

```lua
anim.set(hero, "speed", physics.velocity(body):length(), 12)
```

## anim.speed(inst, state, speed)

Sets a state's speed; 0 pauses, negative plays it backwards.

1 is the clip's own speed.
- `inst` (InstanceId): The model
- `state` (string|integer): Its name or id
- `speed` (number): 1 normal

## anim.state(inst, state) -> info

A state's time, weight, speed and whether it has finished; nil if there is none.

{id, key, time (seconds), normalized (0 start, 1 end, 2.5 halfway through the third loop),
length, weight, target, speed, loop, playing, finished, layer}.

- `inst` (InstanceId): The model
- `state` (string|integer): Its name or id
- returns `info` (table|nil): The state, or nil

```lua
if anim.state(hero, "Attack").finished then anim.play(hero, "Idle", 0.2) end
```

## anim.stop(inst, layer?, fade?)

Stops everything (rest pose), or fades one layer out.

Without a layer it stops at once.
- `inst` (InstanceId): The model
- `layer` (integer, optional): 0..31
- `fade` (number, optional): Seconds (default 0)

## anim.strikeAt(inst, clip, bone, under?) -> seconds

A swing's strike in a clip, when the weapon hand is out in front.

Seconds from the clip's start at which the bone (the weapon hand) is furthest forward while it
moves at least a third as fast as its fastest: the blade in front of the swinger, in what it hits.
under names the bone an upper-body layer's mask starts below (the hips), so the hand is measured as
that layer plays it. Play a swing at speed strikeAt / (windup + active / 2) and the blade passes
through the target in the middle of combat's active window (task 175b).

- `inst` (InstanceId): The model
- `clip` (string): The clip (a part of its name is enough)
- `bone` (string): The bone, e.g. hand_r
- `under` (string, optional): The layer mask's parent bone, e.g. pelvis
- returns `seconds` (number|nil): nil if the clip or bone isn't there or never moves

```lua
local at = anim.strikeAt(body, "Sword_Regular_A", "hand_r", "pelvis")
if at then anim.play(body, "Sword_Regular_A", { layer = 1, mode = "fromStart", loop = false, speed = at / 0.25 }) end
```

## anim.time(inst, state, normalized, fireEvents?)

Jumps a state to a normalized time (0 start, 1 end).

Events between are skipped unless fireEvents is true.
- `inst` (InstanceId): The model
- `state` (string|integer): Its name or id
- `normalized` (number): 0..1 (more is later loops)
- `fireEvents` (boolean, optional): Default false

## anim.transitions(inst, source) -> ok, reason

Loads named transitions (clip, fade, events) from a file or JSON; true, or nil and why.

{"transitions": [{name, clip, fade, mode, curve, speed, layer, loop, start, end,
events: [{at, name}]}], "fades": [{from, to, fade, mode}]}. anim.play then plays a
transition by its name with its own settings.

- `inst` (InstanceId): The model
- `source` (string): A file in the game's folder, or JSON text
- returns `ok` (boolean|nil): true when loaded
- returns `reason` (string|nil): Can't read it, or what is wrong

## anim.weight(inst, mixer, child, weight)

Sets one child's weight in a manual mixer (children count from 1).

For blends a script decides itself (a face, a lean).
- `inst` (InstanceId): The model
- `mixer` (string|integer): A manual mixer
- `child` (integer): 1-based
- `weight` (number): 0..1
