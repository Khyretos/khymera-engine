# character

A walking character a script steers - the capsule players use, over the level's bodies and a loaded scene.

A character controller a script owns (khy::RigidWorld characters): a capsule that walks on the
level's bodies and a loaded scene's collision, climbs steps, slides along walls and falls. The script
says where to go with character.move each frame; the physics step does the walking. It draws nothing:
put a model on it with models.spawn and models.move if it should be seen. Made for walkers in tests
(tools/check_game with a script that walks an exported dungeon from the entrance to the boss, docs/WORLD_GENERATORS.md
"Walking a dungeon") and for simple NPCs. Any script can use a character's id; it belongs to the script that spawned it and goes when that script reloads;
at most 64 per script (ScriptModule::maxCharactersPerScript). Needs Jolt physics.


## character.count() -> n

How many characters all scripts have now.

A budget check: each script can have 64.
- returns `n` (integer): Characters

## character.drawPosition(id) -> pos

Where to draw its model this frame.

The feet between the last two physics steps, as the frame is drawn (the player's body is drawn so too). A model put at character.position moves only on physics steps, so on a fast screen it stands still and then jumps.
- `id` (integer): From character.spawn
- returns `pos` (Vec): Feet, smoothed between physics steps

## character.grounded(id) -> onGround

Whether it stands on something.

False while it falls or jumps; a character on a slope or a step is still on the ground.
- `id` (integer): From character.spawn
- returns `onGround` (boolean): True on the ground

## character.limbs(id, model, opts)

Limb wraps while it stands, its capsule while it walks.

For crowds: a person standing at its spot (slower than 0.3 m/s) gets one convex hull per limb of its model, in the pose it stands in, so a push, a hit or a thrown thing meets its real arms; it walks with its capsule. It stays a stander until pushed more than 0.5 m off its spot or until character.move asks it to move. A switch waits until the new shape touches nobody. Costs 0.1 to 1.2 ms a step for 1,000 people over capsules alone (research bench, one core). nil turns it off.
- `id` (integer): From character.spawn
- `model` (integer): The model.spawn instance that is its look (it must be skinned), or nil to turn it off
- `opts` (table): Optional {standSpeed = 0.3 (m/s), leaveDistance = 0.5 (m)}

## character.move(id, velocity, jump?)

Sets how fast it walks (horizontal, m/s) until the next call; jump is optional.

Vec(0, 0, 0) stands still. The height of the Vec is ignored. A character that is not on the ground keeps falling.
- `id` (integer): From character.spawn
- `velocity` (Vec): Wanted speed in metres per second, x and z
- `jump` (boolean, optional): Jump on the next physics step

## character.position(id) -> pos

Where its feet are.

The feet, not the middle; read it every frame to follow the character.
- `id` (integer): From character.spawn
- returns `pos` (Vec): Feet

## character.remove(id)

Takes the character out of the world.

The id is not valid afterwards; character.valid says so.
- `id` (integer): From character.spawn

## character.spawn(opts) -> id

Makes a character standing at pos; returns its id.

The feet start at pos; give it a moment to settle on the ground (a few frames) before reading grounded.

- `opts` (table): The character
- returns `id` (integer): For the other character functions

## character.teleport(id, pos)

Puts its feet at pos.

It keeps nothing of its old speed and starts to fall from the new place.
- `id` (integer): From character.spawn
- `pos` (Vec): Where the feet go

## character.valid(id) -> ok

Whether id is a script's character that is still in the world.

Use it when a script keeps an id across a reload, as the node library does.
- `id` (integer): A character id
- returns `ok` (boolean): True while it exists

## character.velocity(id) -> v

How fast it moves now.

The speed it actually has, so a character that pushes against a wall reads nearly 0.
- `id` (integer): From character.spawn
- returns `v` (Vec): Metres per second
