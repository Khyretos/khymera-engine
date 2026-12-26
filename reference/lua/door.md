# door

Doors you open on purpose - hold, push or pull with the stick; locked, rusty and barred doors.

Doors (khy/Door.h, docs/DUNGEON_RULES.md "Doors you open on purpose", task 210). Pure logic: the game
turns its model to the door's angle (about the hinge, yaw - angle) and drops its collider when
passable. Hold interact near the handle and the stick pushes the door (towards it) or pulls it; it
only swings its own way (away from its push side). A locked door (lock = "key") budges and after a
moment says "Locked. We need a key."; the key of its level opens it. A rusty door says it could be
forced: run into it from the push side and it bursts open, loudly. A barred door opens only from
inside (door.open, or a step with inside = true).


## door.add(opts) -> id

A door - its hinge, which way it opens and its lock.

The closed door runs from the hinge along (cos yaw, 0, -sin yaw) for width metres.
- `opts` (table): The door
- returns `id` (integer): For step, get, open and remove

```lua
local d = door.add{hinge = Vec(-0.7, 0, 4), yaw = 0, width = 1.4, lock = "key", level = 1}
```

## door.clear()

Takes every door away.

A new level.

```lua
door.clear()
```

## door.get(id) -> door

A door's state, or nil.

Its angle, whether it is passable, its lock and where its handle is.
- `id` (integer): The door
- returns `door` (table|nil): {id, angle, passable, lock, level, unlocked, broken, handle, middle, hinge, yaw, width}

```lua
if door.get(d).passable then physics.remove(body) end
```

## door.open(id, angle?)

A script swings it (the guard from inside, a lever).

To the angle given (default fully); a barred door opened this way is unbarred.
- `id` (integer): The door
- `angle` (number, optional): Degrees (default maxAngle)

```lua
door.open(d)
```

## door.remove(id)

Takes a door away.

Its number is not used again.
- `id` (integer): The door

```lua
door.remove(d)
```

## door.step(id, input, dt?) -> result

One frame of the player at a door - returns the door and what happened.

The result has the door's fields (as door.get) and: reach (held and in reach: put the hand on
`hand`, player.reach), hand, pushSide, budge (it rattles but won't move), say (a bubble to show now,
"" none), noise (dB at 1 m made this frame, for hearing.noise), bashed, unlockedNow.

- `id` (integer): The door
- `input` (table): What the player does
- `dt` (number, optional): Seconds
- returns `result` (table): {id, angle, passable, lock, level, unlocked, broken, handle, middle, hinge, yaw, width, reach, hand, pushSide, budge, say, noise, bashed, unlockedNow}

```lua
local x, y = input.axis("move")
local r = door.step(d, {hold = input.held("interact"), stick = y, player = player.position(), keys = {1}}, dt)
if r.reach then player.reach(r.hand, {hand = "left", hold = 0.15}) end
```

## door.texts() -> texts

The bubbles' words (locked, rusty, barred, unlock), to translate.

Plain English; a game may show its own.
- returns `texts` (table): {locked, rusty, barred, unlock}

```lua
print(door.texts().locked)
```
