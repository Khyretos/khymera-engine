# voxel

Voxel worlds for caves, overhangs and ground you can dig into and build on.

Voxel worlds (khy/VoxelField.h, khy/Isosurface.h, docs/VOXELS.md). The heightfield terrain
stays the land; a voxel world fills only the places it cannot: a hill with caves and ledges,
a cut-stone ruin, a diggable plot. A world is a box of points 0.5 m apart by default (0.25 m
for four times the detail at about four times the cost). It is made on worker threads at the
start and drawn and given collision chunk by chunk (32 x 32 x 32 points); the frame never
waits. After that it changes only where it is marked deformable. A dig or a build changes
the points on the main thread (a fraction of a millisecond) and meshes the touched chunks
again on the workers. Four meshers: smooth (marching cubes, soft ground), sharp (dual
contouring, cut stone keeps its corners), nets (surface nets) and blocks (greedy cubes).
Every setting is in the editor's Voxels view.


## voxel.build(w, pos, radius, material, opts?) -> boolean, string

Adds ground of a material in a ball (or a cube).

Only inside the deformable zones.
- `w` (integer): The world
- `pos` (Vec): The middle
- `radius` (number): Metres
- `material` (string): A material's name
- `opts` (table, optional): {shape = 'cube'}
- returns `None` (boolean): true if it changed
- returns `None` (string): Why not

```lua
voxel.build(w, hit, 1, "stone", { shape = "cube" })
```

## voxel.create(opts) -> integer

Makes a voxel world; it fills on the workers and appears a few chunks a frame.

The ground is the terrain's heights (ground = "terrain") or noise hills (groundY, hills),
plus ledges (overhang) and tunnels (caves), plus solid or carved boxes (blocks). Without
materials it uses grass on dirt on stone. Edits made before it is ready wait for it.

- `opts` (table): The world
- returns `None` (integer): The world

```lua
local w = voxel.create{ pos = Vec(-16, 0, -16), size = Vec(32, 16, 32), caves = 0.6, deformable = true }
```

## voxel.deformable(w, pos) -> boolean

Whether edits may change the world at a point.

Edits (dig, build, paint, smooth) only change the field inside the world's deformable zones; outside them they do nothing. Test here first to tell the player.
- `w` (integer): The world
- `pos` (Vec): The point
- returns `None` (boolean): true inside a deformable zone

```lua
if voxel.deformable(w, hit) then voxel.dig(w, hit, 1) end
```

## voxel.dig(w, pos, radius, opts?) -> boolean, string

Takes the ground away in a ball (or a cube).

Only inside the deformable zones; outside it returns false and why.
- `w` (integer): The world
- `pos` (Vec): The middle
- `radius` (number): Metres (half the side for a cube), 0.05..32
- `opts` (table, optional): {shape = 'cube'}
- returns `None` (boolean): true if it changed (or waits for the world to be ready)
- returns `None` (string): Why not

```lua
voxel.dig(w, hit, 1.2)
```

## voxel.distance(w, pos) -> number

Metres from a point to the ground's surface; negative inside it.

The signed distance stored in the field, read between the nearest points: positive in the air, negative in the ground. Useful for placing things on the surface or testing a spot before a dig.
- `w` (integer): The world
- `pos` (Vec): The point
- returns `None` (number): Metres

```lua
local inside = voxel.distance(w, p) < 0
```

## voxel.farGround(distance?, levels?) -> distance, levels

Far ground built from fewer points (smooth worlds), or reads the setting.

Chunks of smooth worlds farther than distance metres from the camera are meshed from every 2nd point (a quarter of the triangles), twice as far from every 4th, up to levels steps. Thin joining strips keep the surface closed where two levels meet (the Transvoxel algorithm), and a chunk is meshed again on the workers when the camera moves it to another level. 0 turns it off. The editor's Voxels panel has the same two settings.
- `distance` (number, optional): Metres; 0 = every chunk full
- `levels` (integer, optional): 1 to 3: every 2nd, 4th or 8th point at the farthest
- returns `distance` (number): The setting now
- returns `levels` (integer): The levels now

```lua
voxel.farGround(60, 2)
```

## voxel.holes(w, on?) -> integer

Cuts the terrain away where the world owns the ground, or puts it back.

The terrain samples halfway into the world's edge fade (the box, or its round zone) become holes, so caves and digs open to the sky and the voxel ground is what is walked on and drawn; the terrain's cut rim lies just over the voxel ground, which follows the same heights there. Done once the world is drawn (at once when it already is), again after each regenerate, and undone when the world is removed or its script goes. Only the samples it took come back: holes a script or the brush made stay. The editor's Voxels panel has the same switch.
- `w` (integer): The world (ground = 'terrain')
- `on` (boolean, optional): false puts the terrain back
- returns `None` (integer): Terrain samples cut now (0 while it is still being made)

```lua
voxel.holes(hill)
```

## voxel.info(w) -> table

What the world costs and holds.

name, mesher, state ('filling', 'meshing', 'ready'), cell, chunks, surfaceChunks,
mixedChunks, fieldBytes, meshBytes, triangles, edits, points, and the milliseconds fillMs
(wall), meshMs (worker time), readyMs, editMs (the last edit on the main thread) and
remeshMs (from that edit to its chunks drawn).

- `w` (integer): The world
- returns `None` (table): The numbers

```lua
print(voxel.info(w).triangles)
```

## voxel.list() -> table

Every voxel world there is.

The ids of every voxel world any script has made, in the order they were made.
- returns `None` (table): The worlds

```lua
for _, w in ipairs(voxel.list()) do print(voxel.info(w).name) end
```

## voxel.material(w, pos) -> string

The material at a point, nil in the air.

The name of the material at the point (from voxel.create's materials) when it is in the ground or within one cell of its surface; nil further out in the air.
- `w` (integer): The world
- `pos` (Vec): The point
- returns `None` (string): The material's name, or nil

```lua
local m = voxel.material(w, feet)
```

## voxel.mesher(w, name?) -> string

The mesher, or swaps it (every chunk is meshed again on the workers).

Without a name, returns the world's mesher. With one, every chunk is meshed again on the worker threads with that mesher and swapped in when ready; the field and the edits stay.
- `w` (integer): The world
- `name` (string, optional): 'smooth', 'sharp', 'nets' or 'blocks'
- returns `None` (string): The mesher now

```lua
voxel.mesher(w, "blocks")
```

## voxel.paint(w, pos, radius, material) -> boolean, string

Changes the material of the ground within a radius, keeping its shape.

Only inside the deformable zones.
- `w` (integer): The world
- `pos` (Vec): The middle
- `radius` (number): Metres
- `material` (string): A material's name
- returns `None` (boolean): true if it changed
- returns `None` (string): Why not

```lua
voxel.paint(w, hit, 2, "dirt")
```

## voxel.ray(w, from, dir, max?) -> Vec, Vec, string, number

Where a ray first meets the ground.

Marches the distance field; nil when it hits nothing.
- `w` (integer): The world
- `from` (Vec): The start
- `dir` (Vec): The direction
- `max` (number, optional): Metres
- returns `None` (Vec): Where
- returns `None` (Vec): The surface normal
- returns `None` (string): The material's name
- returns `None` (number): Metres from the start

```lua
local p, n, m = voxel.ray(w, camera.position(), camera.forward(), 8)
```

## voxel.ready(w) -> boolean, number

Whether every chunk is drawn, and how far it is.

Filling is the first half, meshing and drawing the second.
- `w` (integer): The world
- returns `None` (boolean): true when every chunk is drawn
- returns `None` (number): 0..1

```lua
local done, f = voxel.ready(w)
```

## voxel.regenerate(w, opts?)

Makes the world again with another cell size, seed or cave amount; edits replay on top.

Fills the world again from its recipe with the new cell size, seed or cave amount, on the worker threads. The logged edits are in world units, so they replay at any cell size; keepEdits = false starts clean.
- `w` (integer): The world
- `opts` (table, optional): What changes

```lua
voxel.regenerate(w, { cell = 0.25 })
```

## voxel.remove(w) -> boolean

Takes a world away.

Worlds also go when the script that made them is unloaded.
- `w` (integer): The world
- returns `None` (boolean): false if there was no such world

```lua
voxel.remove(w)
```

## voxel.show(w, visible?)

Shows or hides a world (it keeps colliding).

A hidden world is not drawn but keeps its static bodies, so things still stand on it and rays still hit it.
- `w` (integer): The world
- `visible` (boolean, optional): false hides it

```lua
voxel.show(w, false)
```

## voxel.smooth(w, pos, radius, strength?) -> boolean, string

Rounds off the ground within a radius.

Only inside the deformable zones.
- `w` (integer): The world
- `pos` (Vec): The middle
- `radius` (number): Metres
- `strength` (number, optional): 0..1 of a pass
- returns `None` (boolean): true if it changed
- returns `None` (string): Why not

```lua
voxel.smooth(w, hit, 2)
```

## voxel.sound(w, material) -> string

The sound event a material gave in voxel.create.

The sound event name the material was given in voxel.create (for dig and build sounds), or an empty string if it has none.
- `w` (integer): The world
- `material` (string): A material's name
- returns `None` (string): The sound event

```lua
audio.play(voxel.sound(w, m), p)
```
