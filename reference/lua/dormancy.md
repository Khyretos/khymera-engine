# dormancy

Buildings that stay one static mesh until a player is near or something hits them.

Dormancy (G430, khy/Dormancy.h): a town of breakable houses cannot keep every piece and joint of every house in the
world. Register each house with dormancy.add; it starts dormant (the game shows one static mesh and a simple collider).
When any player comes within the wake distance of its edge, or dormancy.touch / touchAt says it was hit, the engine
calls its `wake` function: the game builds the pieces (house.plan, breakable.structure, or breakable.load of a baked
wreck). When every player is beyond the sleep distance for the settle time and the pieces are at rest (dormancy.rest),
it calls `sleep(id, changed)`: the game bakes the changed state back (breakable.save) and shows the static mesh again.
Per player: one near player is enough to wake it, all must be far to sleep it. The wake distance is shorter than the sleep
distance, so a player at the edge does not make it flicker.


## dormancy.add(spec) -> id

Adds a building, dormant unless awake = true; returns its id.

A building at pos with a radius (m) kept clear of near players. wake and sleep are functions the engine calls.
- `spec` (table): {pos = Vec, radius = m, awake = false, wake = function(id), sleep = function(id, changed)}
- returns `id` (integer): The building's id

```lua
local house = dormancy.add { pos = Vec(20, 0, 10), radius = 12, wake = function(id) buildPieces(id) end,
                             sleep = function(id, changed) if changed then bake(id) end showStatic(id) end }
```

## dormancy.changed(id)

Its pieces moved or broke by themselves (a fire, a collapse): bake again when it sleeps.

Sets the changed flag that sleep() reports.
- `id` (integer): From dormancy.add

```lua
dormancy.changed(house)
```

## dormancy.config(spec)

Sets the wake and sleep distances, the settle time and the sleeps per frame.

wake and sleep are metres from a building's edge (sleep is kept above wake), settle is seconds. sleepsPerFrame (1; 0 = no
limit) is the most buildings put to sleep in one frame: each sleep may bake a static mesh, and eight at once on town 1's
first visit took 7 s in one phone frame (G430); the others wait, ready, for the next frames.

- `spec` (table): {wake = 8, sleep = 16, settle = 2, sleepsPerFrame = 1}: any of them

```lua
dormancy.config { wake = 10, sleep = 25 }
```

## dormancy.counts() -> awake, dormant

How many buildings are awake and dormant.

Awake first, then dormant.
- returns `awake` (integer): Awake
- returns `dormant` (integer): Dormant

```lua
local awake, dormant = dormancy.counts()
```

## dormancy.remove(id)

Forgets a building.

Takes the building away (its functions are not called again).
- `id` (integer): From dormancy.add

```lua
dormancy.remove(house)
```

## dormancy.rest(id, atRest)

Whether all the building's pieces are at rest; it does not go to sleep while they are not.

Default true.
- `id` (integer): From dormancy.add
- `atRest` (boolean): True when nothing of it moves

```lua
dormancy.rest(house, breakable.flying() == 0)
```

## dormancy.state(id) -> state

"awake" or "dormant".

Whether the building's pieces exist now.
- `id` (integer): From dormancy.add
- returns `state` (string): awake or dormant

```lua
if dormancy.state(house) == "awake" then end
```

## dormancy.touch(id)

A blow or a blast on a building: it wakes at the next frame, whoever is near.

Also marks it changed, so it is baked again when it sleeps.
- `id` (integer): From dormancy.add

```lua
dormancy.touch(house)
```

## dormancy.touchAt(pos, reach?) -> n

Touches every building within reach of a point (a blast); returns how many.

A building is touched when the point is within reach m of its edge.
- `pos` (Vec): Where
- `reach` (number, optional): m beyond the edge (default 0)
- returns `n` (integer): Buildings touched

```lua
dormancy.touchAt(hit.pos, 3)
```
