# slots

Places on a character's body where things are worn or carried.

A slot is a bone, a place and a turn on a character's model, with optional tags an item needs to fit it. The editor's
Object tab places slots (Slots > Body: hip_l, hip_r, back or a slot of your own on any bone) and saves them with Save
interactions (interactions.json). slots.add and slots.remove
change only the running game's copy: Lua writes no file.


## slots.add(inst, slot) -> ok, why

Adds a slot, or changes the one with that name, in the running game.

For every copy of the character's asset. The table is {name, bone, pos, rot, fits}; bone is a name such as "pelvis"
or "spine_03". Nothing is written to a file: the editor's Save interactions keeps it.

- `inst` (InstanceId): The character
- `slot` (table): {name, bone, pos, rot, fits}
- returns `ok` (boolean): The slot is there
- returns `why` (string): Why not, when it isn't

```lua
slots.add(player.body(), {name = "hip", bone = "pelvis", pos = Vec(0.15, 0, 0)})
```

## slots.attach(inst, name, item, scale?) -> ok, why

Puts an item in a slot; it rides along until slots.detach.

A slot with tags (fits) only takes an item carrying one of them.
- `inst` (InstanceId): The character
- `name` (string): The slot's name
- `item` (InstanceId): The model to put there
- `scale` (Vec|number, optional): Its size in the slot, one number or per axis (default 1: the slot replaces its spawn scale)
- returns `ok` (boolean): It is in the slot
- returns `why` (string): Why not, when it isn't

```lua
slots.attach(player.body(), "hip", torch)
```

## slots.detach(item)

Lets go of an item a slot holds; it stays where it was.

Does nothing to a model that is not attached.
- `item` (InstanceId): The item in a slot

## slots.list(inst) -> slots

The character's slots.

Each is {name, bone, pos, rot, fits}; pos and rot are in the bone's space.
- `inst` (InstanceId): The character
- returns `slots` (table): A list of {name, bone, pos, rot, fits}

## slots.remove(inst, name) -> removed

Takes a slot away in the running game.

As slots.add, only the running game's copy changes.
- `inst` (InstanceId): The character
- `name` (string): The slot's name
- returns `removed` (boolean): There was such a slot

## slots.where(inst, name) -> pos, forward, up

Where a slot is in the world now.

Gives nil when the character has no such slot or bone.
- `inst` (InstanceId): The character
- `name` (string): The slot's name
- returns `pos` (Vec): The slot's place, or nil
- returns `forward` (Vec): Its forward direction
- returns `up` (Vec): Its up direction
