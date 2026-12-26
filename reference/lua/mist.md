# mist

Low mist on the ground that parts round whatever moves through it.

Ground mist (khy/GroundMist.h, docs/RENDERING_PRINCIPLES.md "Ground mist"): a low layer of
mist that reacts. Walkers part it, a run leaves a swirling wake, a swing or a blast throws it
aside into a bank that rolls back, and it drifts and rolls with the wind. It is a flat map
seen from above (128 x 128 cells over 64 m by default) that follows the camera, costs a
fraction of a millisecond a frame, and gives the same mist for the same pushes and gusts on
every machine. It needs the Vulkan renderer; it drifts with the weather's wind unless you
give it one (mist.wind). The player's "Ground mist" setting scales how thick it is drawn.


## mist.at(pos) -> number, number

How much mist stands at a point, and the height of the ground under it.

0 is none and 1 is full (up to 2.5 in a bank of shoved mist); 0 without mist or outside its square. For "is the player hidden?".
- `pos` (Vec): A world position (its height is not used)
- returns `None` (number): The mist there, 0..2.5
- returns `None` (number): The height of the ground the mist lies on there

```lua
local hidden = mist.at(player.position()) > 0.5
```

## mist.focus(pos?)

Keeps the mist's square centred on a point instead of the camera.

For a game whose camera looks from far away, pass the player's position every frame. Without a position it follows the camera again.
- `pos` (Vec, optional): The centre; left out, the camera

```lua
mist.focus(player.position())
```

## mist.ground(on)

Lays the mist on the script's terrain, or back on a flat height.

true: where the terrain is (terrain.create or terrain.stream) the mist lies on its hills and
in its valleys; elsewhere on the flat `base` height. Each cell reads the ground once, as it
comes into the mist's square, so call it again after sculpting the terrain.

- `on` (boolean): true for the terrain, false for the flat base height

```lua
mist.ground(true)
```

## mist.gust(pos, dir, strength, radius?, spread?)

A burst of air, once, that throws the mist aside.

For an axe swing, a throw, a jump landing or an explosion. The mist in its way is thrown
aside, piles up in a bank at its edge and rolls back. Only counts inside the mist (from at
most the mist's top plus half the radius above the ground).

- `pos` (Vec): Where the air starts
- `dir` (Vec): Which way it blows (its height is not used); Vec(0, 0, 0) blows all ways out, a blast
- `strength` (number): Metres per second where it starts: 4 a landing, 8 a hard swing, 14 a grenade
- `radius` (number, optional): Metres it reaches
- `spread` (number, optional): 0 a narrow jet .. 1 a half circle

```lua
mist.gust(player.position() + Vec(0, 1, 0), player.facing(), 8, 4)
```

## mist.info() -> table

Whether there is mist, what it costs and how many pushes reached it.

pushes is 0 while you push when the pushes are above the mist or off its square.
- returns `None` (table): The mist now

```lua
print(mist.info().ms)
```

## mist.off()

Takes the mist away.

mist.set brings it back from its resting pattern.

```lua
mist.off()
```

## mist.push(pos, radius?, velocity?)

Something is here this frame and shoves the mist aside.

Call it every frame for as long as the thing is there, with how fast it moves: a walker at
hip height, a ball where it is. A push only counts inside the mist: at most the mist's
thickness plus the radius above the ground there. A push at the camera of a third-person
game is above that and moves nothing; push at the character (mist.info().pushes says how
many of the last frame's pushes reached the mist).

- `pos` (Vec): Where the thing is
- `radius` (number, optional): Its size in metres
- `velocity` (Vec, optional): Metres per second; left out, it stands still and clears a hole

```lua
mist.push(player.position() + Vec(0, 0.9, 0), 0.6, velocity)
```

## mist.set(opts?) -> boolean

Turns the mist on, or changes its numbers.

Fields left out keep their value (the defaults the first time). A new size or extent starts the map again.
- `opts` (table, optional): The mist
- returns `None` (boolean): true

```lua
mist.set{thickness = 1.4, coverage = 0.75}
```

## mist.wind(x?, z?) -> number, number

The wind the mist drifts with.

Without arguments it follows the weather's wind (the default). The mist drifts at a share of it (mist.set's wind) and rolls as it goes.
- `x` (number, optional): Metres per second along x
- `z` (number, optional): Metres per second along z
- returns `None` (number): The wind along x it drifts with now
- returns `None` (number): The wind along z

```lua
mist.wind(3, 0)
```
