# twod

2D games - tilemaps, sprites, Tiled/LDtk/Aseprite, platformer and rigid physics, lights.

2D (khy/TwoD.h, docs/TWO_D.md): tilemaps, sprite sheets and animation, platformer bodies,
Box2D rigid bodies and joints, 2D lights with normal maps and shadows, and parallax, drawn over
the 3D view with an orthographic camera. World units, y up. Levels load from Tiled and LDtk,
sprites from Aseprite. Bodies step on the fixed tick, so they replay exactly.


## twod.ambient(r, g, b)

The light everywhere in 2D (1, 1, 1 is as painted, no lighting).

Lower it for night, then add twod.light.
- `r` (number): 0..1
- `g` (number): 0..1
- `b` (number): 0..1

```lua
twod.ambient(0.2, 0.2, 0.35)
```

## twod.animate(id, anim?)

Plays cells on a sprite (frames, fps, loop); with no table it stops.

Calling it again with the same animation keeps it playing, so a state machine can call it every tick. seconds = {...} for uneven frames.
- `id` (integer): A sprite
- `anim` (table, optional): {frames = {0, 1, 2}, fps = 10, loop = true}

```lua
twod.animate(hero_sprite, knight.tags.walk)
```

## twod.aseprite(name, file, opts?) -> sprite, reason

Makes an atlas from an Aseprite or LibreSprite file, with its tags as animations.

Returns {atlas, frames, width, height, columns, seconds, tags}; tags[name] is ready for twod.animate.
- `name` (string): The atlas name
- `file` (string): A .aseprite file
- `opts` (table, optional): Options
- returns `sprite` (table|nil): The atlas and tags
- returns `reason` (string|nil): Why not

```lua
local knight = assert(twod.aseprite("knight", "art/knight.aseprite"))
```

## twod.atlas(name, image, columns, rows, opts?) -> atlas, reason

Names a sprite sheet or tileset of columns x rows cells; returns the name, or nil and why.

Cell 0 is the top-left, then left to right, top to bottom. Pixel art is drawn crisp; smooth = true for painted art. normal names a normal map laid out as the image.
- `name` (string): The atlas name
- `image` (string): An image in the game's folder
- `columns` (integer): Cells across
- `rows` (integer): Cells down
- `opts` (table, optional): Options
- returns `atlas` (string|nil): The name
- returns `reason` (string|nil): The image is not there

```lua
assert(twod.atlas("tiles", "art/tiles.png", 8, 8))
```

## twod.awake(id) -> awake

True while a rigid body moves (bodies at rest sleep).

Sleeping bodies cost nothing until something touches them.
- `id` (integer): A rigid body (twod.rigid)
- returns `awake` (boolean): Awake

## twod.background(r, g, b, a?)

Fills the screen with a colour first (a 2D game over no 3D scene).

Without it the 2D layer draws over the 3D view; a = 0 draws over it too.
- `r` (number): 0..1
- `g` (number): 0..1
- `b` (number): 0..1
- `a` (number, optional): 0..1

```lua
twod.background(0.1, 0.12, 0.2)
```

## twod.body(opts) -> body

A platformer box that slides along tiles, never through walls; returns its id.

Kinematic by design: crisp, predictable movement. solid = false makes a trigger (coins, doors). snap = false stops it hugging slopes going down.
- `opts` (table): The body
- returns `body` (integer): The body

```lua
hero = twod.body{pos = Vec(2, 3), size = Vec(0.8, 0.9)}
```

## twod.bounds(minX?, minY?, maxX?, maxY?)

Keeps the view inside a box of the world, so the camera never shows past a level's edges.

The camera stops where the view would show past an edge; a view bigger than the box is centred on it. No arguments lifts it.
- `minX` (number, optional): Left edge
- `minY` (number, optional): Bottom edge
- `maxX` (number, optional): Right edge
- `maxY` (number, optional): Top edge

```lua
twod.bounds(0, 0, level.width, level.height)
```

## twod.camera(x?, y?, height?) -> x, y, height

Points the 2D view at x, y, showing height units top to bottom; returns all three.

The width follows the window. World units, y up. With no arguments it only reads.
- `x` (number, optional): Where it looks
- `y` (number, optional): Where it looks
- `height` (number, optional): Units shown top to bottom
- returns `x` (number): Where it looks now
- returns `y` (number): Where it looks now
- returns `height` (number): Units shown

```lua
twod.camera(hero_x, 6, 14)
```

## twod.contacts() -> list

Rigid bodies that started touching this tick ({a, b, point, normal, speed}).

speed is how hard they met (for a sound or damage); 0 is a tile, -n the twod.body n.
- returns `list` (table[]): {a, b, point, normal, speed} each

## twod.dungeon(name) -> dungeon

A dungeon made in the editor's 2D panel, as places in the world.

The 2D panel's Dungeon section (Make dungeon, then Save) writes a dungeon into the project: a tilemap with walls and floor, the
start, the exit, every room, 2 enemies in each room but the first and the coins, all the same for the same seed. This gives them as
world positions (cell centres). The tilemap is a project tilemap of the same name and is drawn and collides with no script.

- `name` (string): The dungeon's name in the 2D panel
- returns `dungeon` (table): {map = layer id, floorTile, wallTile (the tile numbers), view = "top-down"|"isometric"|"side-scroller", gravity = true for the side-scroller, seed, width, height, tile, start = Vec, exit = Vec, rooms = {{pos, size}, ...}, enemies = {Vec, ...}, coins = {Vec, ...}}, or nil and why

```lua
local d = assert(twod.dungeon("dungeon"))
for _, p in ipairs(d.enemies) do print("enemy at", p.x, p.y) end
```

## twod.force(id, force, at?)

Pushes a rigid body for the next tick (call it every tick for a thruster).

At a point it also turns it.
- `id` (integer): A rigid body (twod.rigid)
- `force` (Vec): The force
- `at` (Vec, optional): World point

## twod.gravity(x?, y?) -> x, y

Reads or sets gravity for bodies and rigid bodies (0, -30 by default).

Units per second squared. With x, y it sets them first.
- `x` (number, optional): Across
- `y` (number, optional): Up
- returns `x` (number): Across
- returns `y` (number): Up

```lua
twod.gravity(0, -20) -- the moon
```

## twod.hit(from, to) -> point, normal, id

The first rigid body or tile on a line - point, normal and id (0 a tile), or nil.

twod.ray sees the twod.body bodies instead.
- `from` (Vec): Start
- `to` (Vec): End
- returns `point` (Vec|nil): Where
- returns `normal` (Vec): Surface direction
- returns `id` (integer): The rigid body, 0 a tile

## twod.isoPlan(name, pos) -> plan

The other way, from a drawn point of an isometric dungeon back to its collision grid.

Use it to find the grid cell under the mouse. nil when the dungeon is not isometric.
- `name` (string): The dungeon's name
- `pos` (Vec): A drawn point, in world units
- returns `plan` (Vec|nil): The point on the collision grid

```lua
local cell = twod.isoPlan("dungeon", mouseWorld)
```

## twod.isoScreen(name, pos) -> screen

Where a point of an isometric dungeon's collision grid is drawn.

An isometric dungeon keeps a hidden top-down grid that collides (walls stop bodies there) and draws a diamond picture of it. A game moves
things on the grid and puts their sprites at isoScreen(name, gridPosition). nil when the dungeon is not isometric.

- `name` (string): The dungeon's name
- `pos` (Vec): A point on the collision grid, in world units
- returns `screen` (Vec|nil): Where it is drawn

```lua
twod.sprite{atlas = "tiles", frame = 3, pos = twod.isoScreen("dungeon", Vec(26.5, 3.5)), size = Vec(1, 1)}
```

## twod.joint(opts) -> joint

Holds two rigid bodies together (hinge, rope, spring, weld, slider, wheel); returns an id.

a or b left out or 0 is the world. limit in radians (hinge) or units (slider). motor = {speed, max} drives a hinge, slider, wheel or spring.
- `opts` (table): The joint
- returns `joint` (integer): The joint

```lua
twod.joint{type = "hinge", a = seesaw, anchor = Vec(10, 1), limit = {-0.4, 0.4}}
```

## twod.jointAngle(joint) -> angle, speed

A joint's angle (radians, a hinge) or travel, and its speed.

For a hinge, radians; for a slider, units.
- `joint` (integer): The joint
- returns `angle` (number): Radians or units
- returns `speed` (number): Per second

## twod.ldtk(file, opts?) -> level, reason

Loads one LDtk level with its layers, IntGrid collisions and entities.

Returns {level, levels, layers, maps, objects, props, width, height, tile, origin, worldPos, background}, or nil and why. IntGrid values collide unless named in passable.
- `file` (string): A .ldtk project
- `opts` (table, optional): Options
- returns `level` (table|nil): The level
- returns `reason` (string|nil): Why not

## twod.light(opts) -> light

A 2D light that falls off to nothing at radius (with shadows if asked); returns its id.

Lit per pixel, 64 lights on screen at once. height says how sideways it reaches normal-mapped bumps. shadows: walls, rigid bodies and occluders cast them.
- `opts` (table): The light
- returns `light` (integer): The light

```lua
torch = twod.light{pos = Vec(3, 2), color = {1, 0.7, 0.4}, radius = 6, shadows = true}
```

## twod.lightAt(light, pos)

Moves a 2D light.

To follow a torch carrier, set it each frame.
- `light` (integer): The light
- `pos` (Vec): Where

## twod.mass(id) -> mass

A rigid body's mass.

From its shapes and density.
- `id` (integer): A rigid body (twod.rigid)
- returns `mass` (number): Mass

## twod.motor(joint, speed, max?)

Drives a hinge, slider, wheel or spring at a speed (with a max force).

Changes what motor = {...} set on the joint.
- `joint` (integer): The joint
- `speed` (number): Radians or units a second
- `max` (number, optional): Strongest force or torque

## twod.moveTo(id, pos, angle?)

Moves a kinematic body (a lift, a platform) there by the next tick.

It pushes what is in its way and carries what stands on it. Call it each tick.
- `id` (integer): A rigid body (twod.rigid)
- `pos` (Vec): Where
- `angle` (number, optional): Radians

```lua
twod.moveTo(lift, Vec(12, 2 + math.sin(t)))
```

## twod.occluder(opts) -> occluder

An outline that casts 2D shadows (a pillar painted in the backdrop, a fence).

closed = false for an open line.
- `opts` (table): The outline
- returns `occluder` (integer): The occluder

## twod.overlaps() -> pairs

Bodies touching triggers (solid = false) this step, as {a, b} pairs.

For coins, doors and checkpoints.
- returns `pairs` (table[]): {a, b} each

## twod.pick(pos) -> ids

The rigid bodies under a point (dragging with a mouse or a finger).

In world units.
- `pos` (Vec): A point
- returns `ids` (integer[]): Rigid bodies

## twod.pixelsPerUnit(n?) -> ppu

How many screen pixels one world unit is drawn as (0 means the camera's height decides).

With a number here the zoom is whole: the window shows its height in pixels over that many pixels a unit, so a 64 pixel picture
drawn 1 unit big is drawn 1 to 1 (32 or 128 are exact halves and doubles) and its lines stay clean; the camera also lands on
whole pixels, so the picture does not shimmer as it follows someone. twod.camera's height is ignored while this is set.
The 2D panel keeps it in twod_project.json for a project's own tilemaps.

- `n` (number, optional): Pixels a unit (0 off, up to 1024); left out, it only reads
- returns `ppu` (number): The setting now

```lua
twod.pixelsPerUnit(64)
```

## twod.position(id, x?, y?) -> x, y

Reads or sets a body's position.

With x, y it moves it there first.
- `id` (integer): A body (twod.body)
- `x` (number, optional): Across
- `y` (number, optional): Up
- returns `x` (number): Across
- returns `y` (number): Up

## twod.push(id, impulse, at?)

Gives a rigid body an impulse (a kick, a blast); at a point it also turns it.

Changes its speed at once by the impulse over its mass.
- `id` (integer): A rigid body (twod.rigid)
- `impulse` (Vec): The push
- `at` (Vec, optional): World point

```lua
twod.push(ball, Vec(3, 6))
```

## twod.ray(from, dir, length) -> point, id

The first tile or body a ray hits - point and body id (0 a tile), or nil.

Sees twod.body bodies; twod.hit sees rigid bodies.
- `from` (Vec): Start
- `dir` (Vec): Direction
- `length` (number): How far
- returns `point` (Vec|nil): Where it hit
- returns `id` (integer): The body, 0 for a tile

## twod.remove(id)

Removes a sprite, map, light, body, joint or occluder.

The id is no use after this. Every kind shares one id space, so an id only ever removes the thing it was given for.
- `id` (integer): What to remove

## twod.rigid(opts) -> id

A Box2D body that tumbles, rolls and bounces (crates, balls, lifts); returns its id.

shape: box (size), circle (radius), capsule (size) or polygon (3 to 8 points). kind: dynamic, static or kinematic (move it with twod.moveTo). color draws it as flat shapes.
- `opts` (table): The body
- returns `id` (integer): The rigid body

```lua
crate = twod.rigid{pos = Vec(4, 3), size = Vec(1, 1), density = 1, color = {0.7, 0.5, 0.3}}
```

## twod.sensed() -> list

Things entering and leaving sensors this tick ({sensor, visitor, begin}).

begin is true as one enters, false as it leaves.
- returns `list` (table[]): {sensor, visitor, begin} each

## twod.set(id, opts)

Changes a sprite - pos, frame, flip, color, z, visible, rotation, size.

Only the fields given change.
- `id` (integer): A sprite
- `opts` (table): {pos, frame, flip, color, z, visible, rotation, size}

## twod.shape(id, shape)

Adds another shape to a rigid body (an L-shaped piece, a cart with a cabin).

The same shape fields as twod.rigid, plus turn (radians).
- `id` (integer): A rigid body (twod.rigid)
- `shape` (table): {shape, size, radius, points, offset, turn, density, friction, bounce, sensor}

## twod.speed(id, v?) -> v

Reads or sets a rigid body's velocity (units per second).

With a Vec it sets it first.
- `id` (integer): A rigid body (twod.rigid)
- `v` (Vec, optional): Set to this
- returns `v` (Vec): Its velocity

## twod.spin(id, w?) -> w

Reads or sets a rigid body's turning speed (radians a second, counter-clockwise).

With a number it sets it first.
- `id` (integer): A rigid body (twod.rigid)
- `w` (number, optional): Set to this
- returns `w` (number): Radians a second

## twod.sprite(opts) -> sprite

Draws a cell of an atlas at a place (and follows a body); returns its id.

anchor is where pos is on the sprite (0.5, 0.5 the middle). z orders it with the maps (1). unlit ignores 2D lights. body or rigid makes it follow.
- `opts` (table): The sprite
- returns `sprite` (integer): The sprite

```lua
hero_sprite = twod.sprite{atlas = "knight", size = Vec(1, 1), body = hero}
```

## twod.state(id) -> state

What a body touched last step - {ground, slope, normal, ceiling, wall}.

Jump only when ground is true.
- `id` (integer): A body (twod.body)
- returns `state` (table): {ground, slope, normal, ceiling, wall}

## twod.tile(map, x, y, tile?) -> tile

Reads a tile of a map, or sets it (a block broken, a coin taken); 0 is empty.

Tile numbers are the map's (1 is the legend's first character).
- `map` (integer): The map
- `x` (integer): Column
- `y` (integer): Row
- `tile` (integer, optional): Set it to this
- returns `tile` (integer): The tile there

## twod.tileAnim(map, tile, anim?)

Makes every copy of a tile show frames in turn (water, torches); no table stops it.

seconds = {...} instead of fps gives each frame its own time. Only the drawing changes.
- `map` (integer): The map
- `tile` (integer): The map's tile number
- `anim` (table, optional): {frames = {5, 6, 7}, fps = 8} or {frames, seconds}

## twod.tiled(file, opts?) -> level, reason

Loads a Tiled map (.tmx or .tmj) with its layers, collisions and objects.

Returns {layers, maps, objects, props, width, height, tile, origin, background}, or nil and why. Collision comes from solid, oneway and slope properties.
- `file` (string): A map in the game's folder
- `opts` (table, optional): Options
- returns `level` (table|nil): The map
- returns `reason` (string|nil): Why not

```lua
local level = assert(twod.tiled("levels/cave.tmx"))
```

## twod.tilemap(map) -> map

A tile level from rows of text and a legend; solid tiles collide. Returns its id.

The top row first; each legend character is the next atlas cell; . and space are empty. / and \ are ramps; slopes names others. Layers with parallax are not solid unless solid = true.
- `map` (table): The map
- returns `map` (integer): The map

```lua
local level = twod.tilemap{atlas = "tiles", legend = "#=", oneway = "=", rows = {"#....#", "#.==.#", "######"}}
```

## twod.torque(id, t)

Turns a rigid body with a torque for the next tick.

Counter-clockwise positive.
- `id` (integer): A rigid body (twod.rigid)
- `t` (number): Torque

## twod.twist(id, impulse)

Gives a rigid body an angular impulse (a sudden spin).

Counter-clockwise positive.
- `id` (integer): A rigid body (twod.rigid)
- `impulse` (number): Angular impulse

## twod.velocity(id, vx?, vy?) -> vx, vy

Reads or sets a body's velocity (units per second).

With vx, vy it sets them first.
- `id` (integer): A body (twod.body)
- `vx` (number, optional): Across
- `vy` (number, optional): Up
- returns `vx` (number): Across
- returns `vy` (number): Up

```lua
if twod.state(hero).ground and input.pressed("jump") then local vx = twod.velocity(hero); twod.velocity(hero, vx, 12) end
```

## twod.where(id, pos?, angle?) -> pos, angle

Reads a rigid body's position and angle; with a position it teleports it.

Use twod.moveTo for kinematic bodies that should push what is in the way.
- `id` (integer): A rigid body (twod.rigid)
- `pos` (Vec, optional): Teleport here
- `angle` (number, optional): Radians
- returns `pos` (Vec): Where it is
- returns `angle` (number): Radians
