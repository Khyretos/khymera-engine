# interact

What a thing is for and where a body meets it - tags, grab points, sit areas, use zones.

Interactions (khy/Interactions.h, docs/EDITOR.md "Interactions"): per asset in the game's
interactions.json, made in the editor's Interactions section. Tags say what a thing is to the game
(pickup, sittable, garbage...); shapes say where a body meets it: grab points with a hand shape, sit
areas, use zones, in the model's own space. Every copy of an asset shares them; a prefab copy uses
"prefab:<name>", else its model's. player.hold uses the first grab point when no grip is given.


## interact.add(thing) -> id

Makes something usable - outlined, with "E Pick up the lantern" when you walk up to it.

The shared interaction system (docs/INTERACTION.md): walk within reach and it is outlined in white and
prompted low in the middle of the screen; several actions show as a list (wheel / d-pad up-down);
the press calls on(id, action). Fields: inst (a model: the box follows it) or pos, size (m), center,
grow, name, actions (labels or {id, label, input, enabled}; with an inst and none given, its tags in
interactions.json), reach (1.8), above, below, priority, enabled, outline, condition (0..1, the pickup callout
shows "26%"), detail ("x30", "12 kg"), on. nil and why when the game has no InteractionModule.

- `thing` (table): {inst = model or pos = Vec, size = Vec, name = "lantern", actions = {"Pick up"}, on = function(id, action) end}
- returns `id` (integer): The thing (interact.set, interact.remove)

## interact.anims(inst) -> anims

A model's own animations - name, length, loop and who plays it.

A list of tables {name, length, loop, for} in the file's order; for lists who plays it with the thing
("player", "npc"). Empty when the thing has none.

- `inst` (InstanceId): The model
- returns `anims` (table): The animations

## interact.between(inst, from, to, t) -> pose

The body part way from one key pose to another (the in-betweens).

Limbs lead and the body follows, turns take the short way, and hands and elbows go round the body, not through it.

- `inst` (InstanceId): The model
- `from` (string): The pose to start from, by name or id
- `to` (string): The pose to end at, by name or id
- `t` (number): How far along: 0 is from, 1 is to
- returns `pose` (table): The same table as interact.pose, or nil when the thing lacks either pose

## interact.blow(inst, impact, material, opts) -> blow

What one blow of a model's impact point does to a material (can a chisel cut rock).

By the impact's form (a point, a chisel's line edge, a disc tip), impulse, speed and its own material against the
target's (materials.impact). A hitter softer than the target glances off: kind "none", cuts false.

- `inst` (InstanceId): The model
- `impact` (string): The impact point's name or id
- `material` (string): The target's material id ("stone")
- `opts` (table): Optional {thickness, size} of the target (m)
- returns `blow` (table): {kind, radius, depth, energy, force, cuts}, or nil when there is no such impact point or material

## interact.focus() -> id, action, name

What the player would use now - its id, the chosen action and its name, or nil.

Any game's thing (a C++ offer, another script's) counts; nil while nothing is in reach or a menu is open.
- returns `id` (integer): The thing, or nil
- returns `action` (string): The chosen action's id
- returns `name` (string): Its name

## interact.has(inst, tag) -> has

True when a model has that tag (its own, else its asset's).

Reads the copy's own tags when the editor gave it some (Only this copy), else its asset's, in interactions.json.
- `inst` (InstanceId): The model
- `tag` (string): "pickup", "sittable", any word
- returns `has` (boolean): It has the tag

## interact.impacts(inst) -> points

A model's impact points where they are now, with their impulse and radius.

The points marked "Impact point" in the Animation editor's Object tab (a drill's bit, a hammer's face), moving
with their parts. A game hits the world there (breakable.hit, rigid.impulse).

- `inst` (InstanceId): The model
- returns `points` (table): {name, id, kind, pos, forward, up, impulse, radius, form, material, speed, contact} each; a line also a, b (its ends) and length

## interact.inside(inst, shape, pos) -> inside

True when a point is inside one of a model's shapes (a seat, a use zone).

The shape put where the model stands now (turned and scaled with it). A sit plane counts from it up to 0.3 m above.
- `inst` (InstanceId): The model
- `shape` (string): The shape's name ("seat", "front")
- `pos` (Vec): A world point (the player's feet, a hand)
- returns `inside` (boolean): The point is in it

## interact.look(settings?) -> debug

Tunes the outline and the prompt (width, glow, colour, pulse, place, the debug view).

Fields: color (Vec), alpha, width (px at 1080p), glow, glowAlpha, pulse, pulseSpeed (Hz), pad, bottom
(the prompt's place with no outline, a fraction of the screen from the bottom), follow (the prompt
just under the outline, default true), rows, outline, prompt, debug,
debugRadius. Every field is optional; returns whether the debug view is on.

- `settings` (table, optional): {width = 3, glow = 0, debug = true}
- returns `debug` (boolean): The debug view is on

## interact.motor(inst, part, on) -> ok

Runs or stops a part's own motion (a spinning bit, a stroking chisel, a wheel).

The motion is set on the part in the Animation editor's Object tab. False when the part has none.
- `inst` (InstanceId): The model
- `part` (string): The mesh part's name or id
- `on` (boolean): Run it (true) or stop it
- returns `ok` (boolean): The part has a motion

## interact.near(pos, radius, tag?) -> insts

Models with interactions near a point, nearest first (with a tag, only those with it).

Looks at every model instance within the radius (at most 64 come back). Nothing in interactions.json gives an empty list at once.
- `pos` (Vec): Where to look from
- `radius` (number): Metres
- `tag` (string, optional): Only things with this tag
- returns `insts` (table): Instance ids, nearest first

## interact.parts(inst) -> parts

A model's marked parts, their motion and whether it runs.

Empty when nothing is marked on this model.
- `inst` (InstanceId): The model
- returns `parts` (table): {name, id, kind, motion, rate, travel, running} each

## interact.play(inst, name, settings?) -> seconds

Plays a model's own animation (get_on, idle, open) made in the Animations screen.

Turns its parts on their pivots. A one-shot stays at its last key until interact.stop; a speed below 0 plays backwards from the end.
- `inst` (InstanceId): The model
- `name` (string): The animation's name
- `settings` (table, optional): {loop = true, speed = -1}; loop defaults to the animation's own
- returns `seconds` (number): The animation's length

## interact.playing(inst) -> name, seconds, finished

The animation playing on a model - its name, seconds in and whether it finished.

Nothing comes back while none plays.
- `inst` (InstanceId): The model
- returns `name` (string): The animation, or nil
- returns `seconds` (number): Seconds in
- returns `finished` (boolean): A one-shot is at its end

## interact.point(inst, shape) -> shape

One shape of a model where it is now, by its name or id (a grip, a slot, a drill's tip).

A table {name, id, kind, pos, forward, up, part, impulse, radius}; part, impulse and radius only where set. It moves with the part it rides on and with the model's own animation. Nothing when the model has no such shape.
- `inst` (InstanceId): The model
- `shape` (string): The shape's name or id
- returns `shape` (table): The shape, or nil

## interact.points(inst, kind?) -> shapes

A model's shapes where they are now - name, kind, pos, forward, up, half size, hand.

A list of tables {name, kind, pos, forward, up, half, hand, hands} in the file's order; kind is grab, sit
or use; forward is the shape's +z (a palm comes from it, a sitter faces it), up its +y (a handle's axis);
half its half size scaled with the model; hand (grabs only) is power, pinch, two_hands, by_leg, by_handle or trigger (index finger out, for a gun).

- `inst` (InstanceId): The model
- `kind` (string, optional): Only grab, sit or use
- returns `shapes` (table): The shapes (empty when it has none)

## interact.pose(inst, pose) -> pose

One key pose by name or id, with its body points where they are now.

A game (or the in-betweens) moves a body between poses: idle to aim, a wheelbarrow's dump start to dump_end.

- `inst` (InstanceId): The model
- `pose` (string): The pose's name or id
- returns `pose` (table): {name, id, points = {hand_l = {name, id, kind, pos, forward, up}, ...}}, or nil

## interact.poses(inst) -> poses

A model's named key poses, in order.

The poses kept in the Animation Studio (Interactions: Keep pose): idle, aim, a wheelbarrow's dump_end.

- `inst` (InstanceId): The model
- returns `poses` (table): {name, id} each; empty when it has none

## interact.remove(id)

Takes a thing interact.add made away.

The thing is no longer usable; its on function is let go.
- `id` (integer): From interact.add

## interact.rig(inst, inputs, dt?) -> state

One step of a vehicle rig from input axes; sticks follow, joints turn, parts move.

inputs is a table of the game's axes now, -1..1 ({left_y = 1, boom = -0.5}). The sticks ease toward their inputs,
each arm joint turns at its speed while its input is held and stops at its limits (a spinning one, a drill head,
turns on), and the parts move, each after the part it hangs from. speed (m/s forward) and turn (degrees a second,
plus is right) come from the drive (tank: the two track inputs; car: throttle and steer) for the game to move the
body with. interact.rig(inst, nil) stops the rig.

- `inst` (InstanceId): The model
- `inputs` (table): The game's axes, name = -1..1; nil stops the rig
- `dt` (number, optional): Seconds (1/60 when left out)
- returns `state` (table): {speed, turn, controls = {name = -1..1}, joints = {name = degrees}}

```lua
local s = interact.rig(digger, { left_y = 1, right_y = 1, boom = 0.5 }, 1 / 60)
print(s.speed, s.turn, s.joints.boom)
```

## interact.set(id, changes)

Changes a thing interact.add made - its place, words, actions or on/off.

Any of interact.add's fields; the rest stay. enabled = false hides it (a picked-up lantern).
- `id` (integer): From interact.add
- `changes` (table): {enabled = false}, {pos = Vec}, {actions = {...}}

## interact.stop(inst)

Puts a model that interact.play moved back to its own shape.

Does nothing when no animation plays on it.
- `inst` (InstanceId): The model

## interact.tags(inst) -> tags

A model's tags (an empty list when it has none).

The copy's own tags when the editor gave it some (Only this copy, "copy:<key>" in interactions.json), else its asset's, in the file's order.
- `inst` (InstanceId): The model
- returns `tags` (table): Tag names

## interact.vehicle(inst) -> rig

A model's vehicle rig - seat, cameras, sticks with their hands, arm joints and drive.

Set in the Animation editor's Object tab, Vehicle (KD gap 3: boom lift, road roller, skid loader, excavator).
eye and look are the cockpit camera, chase the third-person camera, where they are now. Each control is a stick or
lever {name, id, part, hand (the Grab shape the hand holds), input, min, max}; each joint an arm joint {name, id,
part, input, min, max, speed, spin}. Input names are the game's own axes. Nil when the model has no rig.

- `inst` (InstanceId): The model
- returns `rig` (table): {seat, drive, maxSpeed, turnRate, hud, eye, look, chase, controls, joints}, or nil
