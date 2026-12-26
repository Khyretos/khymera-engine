# prefab

Prefabs - a model with its own lights, effects, sounds and named points, placed as one.

Prefabs (khy/Prefab.h, docs/EDITOR.md "Prefabs"): one file per prefab in the game's prefabs/
folder (<name>.prefab.json). A copy is the model plus its parts: lights, effects and sounds start
with it and move with it; sockets and origins are named places for scripts (a hand on a grip,
where the fire starts). Edit the parts in the editor; every copy follows the file. A script's
copies go when it reloads.


## prefab.behaviour(name, fns)

What every copy of a prefab does - its Script component's functions.

Call it from the prefab's script file (scripts/<prefab>.lua, made by + Add component > Script): start(copy) runs once per copy, update(copy, dt) every frame while the game plays, entered(copy, who) when something walks into its Trigger area (who as in prefab.inside). Saving the file again replaces the functions.
- `name` (string): The prefab's name
- `fns` (table): {start = fn, update = fn, entered = fn}, each optional

## prefab.body(inst) -> body

The physics body of a copy (its Rigid body or Collider component), or nil.

The body physics.velocity, physics.impulse and the rest take. A copy gets one when its prefab has a Collider or a Rigid body (docs/EDITOR.md "Components"); while the editor is open a dynamic body is held still and falls when you press Play.
- `inst` (InstanceId): A copy
- returns `body` (integer|nil): Its body, or nil when it has none

## prefab.hit(inst, hits) -> left

Hits a Breakable copy; it breaks (goes) when its hits run out.

Takes `hits` (1 when left out) from the copy's Breakable count (the prefab's "breakable".hits). At 0 the copy is removed with its parts and body.
- `inst` (InstanceId): A copy
- `hits` (integer): How many hits, 1 when left out
- returns `left` (integer|nil): Hits left, or nil when it is not breakable

## prefab.inside(inst) -> inside

Who stands in a copy's Trigger area now.

A list of tables, one per thing inside: {character = id} for a character, {body = id} for a physics body. Empty when nobody is in it or it has no Trigger area.
- `inst` (InstanceId): A copy
- returns `inside` (table): Who is inside

## prefab.list() -> names

The names of the game's prefabs.

Every prefab file in the game's prefabs/ folder that loaded, sorted.
- returns `names` (table): Prefab names

## prefab.of(inst) -> name

Which prefab a model is a copy of, or nil.

The prefab name of a copy placed by prefab.spawn or from the editor.
- `inst` (InstanceId): The model
- returns `name` (string|nil): The prefab, or nil when it is not a copy

## prefab.parts(what) -> parts

The parts of a prefab or of a copy - name and kind of each.

A list of {name, kind} tables in the file's order; kind is light, effect, sound, model, socket or origin.
- `what` (string|InstanceId): A prefab name or a copy
- returns `parts` (table): The parts

## prefab.point(inst, part) -> pos, forward

Where one part of a copy is in the world now, and which way it faces.

For sockets and origins most of all - where to start a muzzle flash, where a hand holds the grip. Follows the copy's place, turn and scale.
- `inst` (InstanceId): A copy
- `part` (string): The part's name
- returns `pos` (Vec): World position
- returns `forward` (Vec): The part's forward (+z), in the world

## prefab.role(what) -> role

What a prefab is to the game - prop, weapon, tool, interactable or pickup.

The prefab's Kind in the Inspector (its file's "role"). Grip warnings are only for weapons and tools.
- `what` (string|InstanceId): A prefab name or a copy
- returns `role` (string): prop, weapon, tool, interactable or pickup

## prefab.spawn(name, opts?) -> inst, why

Places a copy of a prefab - the model and all its parts; returns the model.

Like models.spawn, with the prefab's parts started and following it. Its bottom is not moved; pos is where the model's origin goes.
- `name` (string): The prefab (prefab.list)
- `opts` (table, optional): Where it goes
- returns `inst` (InstanceId|nil): The model
- returns `why` (string|nil): Why not (only with nil)

## prefab.thing(inst) -> name

The name of a copy for wire.*; its parts are <name>.<part>.

A copy and each of its parts are things to wire (docs/WIRES.md). Lights, sounds and effects answer on and off (lights toggle too). The prefab file's own wires (self and part names) are made for each copy.
- `inst` (InstanceId): The copy
- returns `name` (string|nil): The thing name, or nil when it is not a copy
