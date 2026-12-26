# water

Lakes, ponds, pools and rivers with waves, foam and shallows (ENG-F30, ENG-F87).

Bodies of water (khy/ScriptWater.h): a square lake at a level, a river along a terrain.river
path, or the open sea to the horizon. All have waves (wind, direction, choppiness) and an edge (foam, shallows, wet bank).
At most 16 lakes, rivers and seas.


## water.depth(pos) -> depth

Metres under the water's surface at a point (negative above it), or nil.

How far below the surface the point is now, waves included; nil where there is no water.
- `pos` (Vec): The point (or give x, y, z as three numbers)
- returns `depth` (number|nil): Metres under the surface

```lua
if (water.depth(player_pos) or -1) > 1.2 then swimming = true end
```

## water.height(x, z) -> y

The water surface's height at x, z now (waves included), or nil.

The surface height at a spot, or nil where there is no lake or river.
- `x` (number): World x
- `z` (number): World z
- returns `y` (number|nil): Surface height

## water.lake(opts) -> id

Adds a square lake (x, z, size, level, waves, edge); returns its id.

A square body of water centred at x, z, size metres across, its surface at level.
- `opts` (table): The lake
- returns `id` (Handle): For water.set and water.remove

```lua
local pond = water.lake{x = 10, z = -5, size = 30, level = 0.4, wind = 1}
```

## water.lakes() -> n

How many lakes and rivers there are.

The number of lakes and rivers now.
- returns `n` (integer): Bodies of water

## water.remove(id)

Removes a lake or river.

Takes a lake or river away (nothing happens for an unknown id).
- `id` (Handle): From water.lake or water.river

## water.river(opts) -> id

Adds a river along a path (terrain.river's); returns its id.

A flowing river along a path of points that sit at the water's height (terrain.river returns
one). It flows down the middle at flow m/s on flat ground, faster down slopes and slower at the
banks; foam gathers in bends and rapids.

- `opts` (table): The river
- returns `id` (Handle): For water.set and water.remove

```lua
local path = terrain.river{source = Vec(-60, 30, 0), width = 8}
water.river{path = path, width = 8, flow = 1.2}
```

## water.sea(opts?) -> id

The open sea at a level, out to the horizon round the camera; returns its id.

The open sea: water everywhere at `level`, drawn as rings round the camera out to 12 km, so it
reaches the horizon wherever the camera goes; land above the level hides it (an island stands
in it). One at a time: a second call replaces the first. It counts as one of the 16 bodies of
water, and water.height and water.depth answer for it everywhere.

- `opts` (table, optional): The sea
- returns `id` (Handle): For water.set and water.remove

```lua
local sea = water.sea{level = -3, wind = 7, direction = 40, choppiness = 0.5, bank = 1.5}
```

## water.set(id, opts)

Changes a lake's level or waves (wind, direction, choppiness), or a river's flow.

Changes the waves, for a lake its level (a river's path holds its heights) and for a river how fast it runs.
- `id` (Handle): From water.lake or water.river
- `opts` (table): What to change
