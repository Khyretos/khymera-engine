# terrain

Terrain - hills from noise or a picture, sculpting, painting, erosion, scatter, grass.

Terrain (khy/Terrain.h, docs/TERRAIN.md). One heightmap terrain per game, from noise, a
greyscale picture or flat, with up to four painted layers (grass, rock, dirt, snow), sculpting
brushes, holes, erosion, rivers and biome painting, scattered models and grass that bends in
the wind; or a streamed world of tiles. The script that made it changes it; every script can
read it (height, normal, slope, ground, info).


## terrain.biomes(opts)

Paints the land by height, slope and moisture rules (snow up high, rock on cliffs).

The rules in order, first fit wins; ranges blend over blend of their width. Run it after erosion and rivers.
- `opts` (table): {seed, scale, blend, {layer, height = {lo, hi}, slope = {lo, hi}, moisture = {lo, hi}}, ...}

```lua
terrain.biomes{blend = 0.15, {layer = "snow", height = {120, 1e9}}, {layer = "rock", slope = {40, 90}}, {layer = "grass"}}
```

## terrain.blades(look) -> ok

Draws grass blade by blade where a layer is painted; false takes it away.

Fields: layer, density, height, heightSpread, width, bend, tilt, clumpSize, clumpPull, clumpHeight, rootColor,
tipColor, dryColor, dry, roughness, translucency, wind, radius, near, chunk, seed, maxSlope, maxWet.
Called again it changes the look in place.

- `look` (table): the settings, or false
- returns `ok` (boolean): grass is drawn

## terrain.bladesInfo() -> info

The grass now: chunks, blades and blades drawn; nil when off.

For tests and tuning.

- returns `info` (table): {chunks, blades, drawn}

## terrain.bladesKeepOut(rects) -> count

No grass blades in these world rectangles; replaces the last list.

Each entry is {lo = Vec, hi = Vec}, x and z used (a floor, a slab, a road).

- `rects` (table): list of {lo, hi}; empty clears
- returns `count` (integer): how many rectangles

## terrain.bladesPush(pusher)

Up to two things press the blades down this frame.

Each argument is {pos = Vec, radius = metres}; no arguments lets the blades stand again.

- `pusher` (table): {pos, radius}, up to two

## terrain.bushKit(opts?) -> model

One of the kit's low-poly bushes (round, hedge, flowering, wild) as a model.

Our own bushes in the low-poly style with more detail than a plain ball (khy/TreeKit.h) - dark inner masses, a shell of faceted leaf clusters in three tones (shaded under, sunlit on top), single folded leaves breaking the outline, short stems at the foot, and flowers on the flowering style. 300 to 900 triangles, flat-shaded, one mesh per material. The same style, seed and size give the same bush, made once. Place it with terrain.scatter{model = b} or models.spawn.
- `opts` (table, optional): Which bush
- returns `model` (ModelId): For terrain.scatter or models.spawn

```lua
local b = terrain.bushKit{style = "flowering", seed = 2}; terrain.scatter{model = b, density = 0.3, spacing = 3}
```

## terrain.create(opts?) -> ok, reason

Makes the game's terrain - noise hills, a heightmap picture or flat; true, or nil and why.

One terrain per game; calling it again from the same script replaces it. saved = "name" loads terrain/name.kkterrain (terrain.save).
- `opts` (table, optional): The land
- returns `ok` (boolean|nil): true when made
- returns `reason` (string|nil): Why not

```lua
terrain.create{size = 240, resolution = 257, height = 22, seed = 3, pos = Vec(0, -8, 0)}
```

## terrain.erode(opts?)

Rains on the land - valleys cut in, ridges sharpen, fans of sediment form.

About a second for 100,000 drops on a 257-height terrain. Run it once after create, before placing things. Options: lifetime 40, inertia 0.05, capacity 4, erosion and deposition 0.3, evaporation 0.01, radius 3.
- `opts` (table, optional): The rain

```lua
terrain.erode{droplets = 100000, seed = 2}
```

## terrain.exists() -> exists

True when there is a terrain made with terrain.create.

Any script can ask.
- returns `exists` (boolean): There is one

## terrain.flatten(pos, radius, height?, strength?)

Levels the ground in a circle (a pad for a house); height defaults to pos.y.

The inner 60% is exactly level, the rest blends.
- `pos` (Vec): The brush's middle
- `radius` (number): Metres, above 0
- `height` (number, optional): World height
- `strength` (number, optional): 0..1

```lua
terrain.flatten(Vec(0, 0, 0), 10, 0)
```

## terrain.grass(opts?) -> group, count

Grows tufts of grass that bend in the wind; returns the group and count.

scatter's fields (no model) with grass defaults (density 300, max 30000, maxSlope 40, sway 1), plus height, color and blades.
- `opts` (table, optional): The grass
- returns `group` (integer): For unscatter
- returns `count` (integer): Tufts

```lua
terrain.grass{layer = "grass", radius = 40, density = 400, height = 0.4}
```

## terrain.graze(x, z, radius?, bite?) -> eaten

An animal eats the grass round a spot; returns how many tufts it ate.

Shortens the grass tufts (terrain.grass, never what terrain.scatter placed) within radius of x, z by bite, down to a stub; the grass grows back by itself, all of it in ten minutes.
- `x` (number): World x (or give a Vec as the first argument)
- `z` (number): World z
- `radius` (number, optional): Metres round the spot
- `bite` (number, optional): How much of each tuft goes, 0..1
- returns `eaten` (number): Tufts eaten

## terrain.ground(pos) -> pos

A point put on the ground (its y replaced by the height there).

For placing things.
- `pos` (Vec): A point
- returns `pos` (Vec): On the ground

```lua
local spot = terrain.ground(Vec(10, 0, 20))
```

## terrain.height(x, z?) -> y, on

The ground height at x, z (or a point); the second result is false past the edge.

Past the edge it gives the edge's height. Inside a hole, the ground that was there. nil where no streamed tile is in yet.
- `x` (number|Vec): x, or a point (its x and z)
- `z` (number, optional): z (when x is a number)
- returns `y` (number|nil): Height
- returns `on` (boolean): Inside the terrain

```lua
local y = terrain.height(10, 20)
```

## terrain.hole(pos, radius, cut?) -> holes

Takes the ground away in a circle (a cave mouth); false puts it back.

Drawn and collided alike. The smallest hole is two cells across. Returns how many hole samples there are.
- `pos` (Vec): The brush's middle
- `radius` (number): Metres, above 0
- `cut` (boolean, optional): false fills it again
- returns `holes` (integer): Hole samples now

## terrain.info() -> info

The terrain's size, spacing, corner, owner, holes, and whether editor work is on it.

Any script can read it. edited is true when the editor's saved brush work (terrain_editor.kkterrain) was put on this land when it was made; a script that paints, flattens or cuts the land on every run should leave it alone then.
- returns `info` (table): {size, resolution, spacing, corner, centre, owner, from, holes, edited}

## terrain.isHole(x, z?) -> hole

True over ground a hole took away.

At x, z or a point.
- `x` (number|Vec): x, or a point (its x and z)
- `z` (number, optional): z (when x is a number)
- returns `hole` (boolean): Over a hole

## terrain.layer(layer, look)

Renames, recolours or textures a layer (texture false goes back to the pattern).

texture is an image in the scripts' folder, the project's folder or its assets/ (for imported packs, synty/<Pack>/Textures/...), repeated every scale metres, times tint.
- `layer` (string|integer): A layer
- `look` (table): {name, color, texture, scale, tint, roughness}

## terrain.look(opts)

How the layers are drawn - textured, height blend, triplanar, detiling, virtual texture.

See docs/TERRAIN.md "Virtual texture" for virtual, texelsPerMetre, liveSteepness, bakesPerFrame, virtualMips, virtualCompressed, virtualFeedback.
- `opts` (table): {textured, heightBlend, triplanar, detiling, virtual, ...}

```lua
terrain.look{virtual = true, texelsPerMetre = 64}
```

## terrain.lower(pos, radius, metres)

Lowers the ground in a soft circle by some metres (a dip).

As raise.
- `pos` (Vec): The brush's middle
- `radius` (number): Metres, above 0
- `metres` (number): How much

## terrain.normal(x, z?) -> n

Which way the ground faces at x, z (a unit Vec).

nil where no streamed tile is in yet.
- `x` (number|Vec): x, or a point (its x and z)
- `z` (number, optional): z (when x is a number)
- returns `n` (Vec|nil): Up is Vec(0, 1, 0)

## terrain.paint(pos, radius, layer, strength?)

Paints a layer in a soft circle (a path of dirt), by name or number 1-4.

strength 0..1.
- `pos` (Vec): The brush's middle
- `radius` (number): Metres, above 0
- `layer` (string|integer): A layer
- `strength` (number, optional): 0..1

```lua
terrain.paint(Vec(5, 0, 8), 2.5, "dirt")
```

## terrain.raise(pos, radius, metres)

Raises the ground in a soft circle by some metres (a hill).

Brushes fall off smoothly to nothing at their radius. The collision follows a moment later.
- `pos` (Vec): The brush's middle
- `radius` (number): Metres, above 0
- `metres` (number): How much

```lua
terrain.raise(Vec(-25, 0, 30), 14, 10)
```

## terrain.remove()

Takes the terrain away.

Its scattered things go too.

## terrain.river(opts) -> points

Cuts a river from a source down to the edge or a lake; returns its water line.

A flat bed depth under the ground that never runs uphill, banks easing back, the bed painted (layer = false paints nothing).
- `opts` (table): The river
- returns `points` (Vec[]): Along its water line

## terrain.save(name) -> path, reason

Writes heights, paint, holes and layers to terrain/<name>.kkterrain; returns the path.

terrain.create{saved = name} makes it again. A 257-height terrain is about 330 KB.
- `name` (string): Letters, digits, - and _
- returns `path` (string|nil): The file
- returns `reason` (string|nil): Why not

## terrain.scatter(opts) -> group, count

Puts copies of a model over the terrain by rule (a forest); returns the group and count.

Points come from a jittered grid, so things never pile up or line up. 50,000 scattered things in a game at most.
- `opts` (table): The rule
- returns `group` (integer): For unscatter
- returns `count` (integer): How many were placed

```lua
local forest, n = terrain.scatter{model = models.load("SM_Env_Tree_Pine_01"), density = 3, maxSlope = 25, solid = 0.25}
```

## terrain.scattered() -> n

How many scattered things there are in all.

50,000 at most.
- returns `n` (integer): Things

## terrain.settle() -> behind

Makes the ground's collision now, after edits, so things placed next stand on it.

Edits (flatten, raise, paint's slopes, erode) remake the collision a quarter second after the last one, so a brush stroke stays smooth. A script that edits the land and then places a player or a body on it at once calls this first. Returns true when the collision was behind.
- returns `behind` (boolean): The collision was remade

## terrain.slope(x, z?) -> degrees

How steep the ground is at x, z, in degrees (0 flat, 90 a wall).

On the terrain made with terrain.create.
- `x` (number|Vec): x, or a point (its x and z)
- `z` (number, optional): z (when x is a number)
- returns `degrees` (number): Slope

## terrain.smooth(pos, radius, strength?)

Softens the ground in a circle.

strength 0..1.
- `pos` (Vec): The brush's middle
- `radius` (number): Metres, above 0
- `strength` (number, optional): 0..1

## terrain.stream(opts) -> ok, reason

Ground out of tiles that load round the camera (no edges); true, or false and why.

Heights and meshes are made on worker threads. Tile (x, z) covers x * tile .. (x + 1) * tile metres. files gives sculpted tiles that win over the noise. One or the other: create or stream.
- `opts` (table): The world
- returns `ok` (boolean): Started
- returns `reason` (string|nil): Why not

```lua
terrain.stream{tile = 256, resolution = 129, seed = 4, height = 80, x = {-64, 63}, z = {-64, 63}, loadRadius = 300}
```

## terrain.streamInfo() -> info

How the streamed terrain is doing (loaded, loading, progress, ready, tiles); nil if none.

For a loading screen: progress is 0..1.
- returns `info` (table|nil): {loaded, loading, progress, ready, tiles}

## terrain.streamStop()

Stops streaming and unloads every tile.

terrain.stream starts again.

## terrain.tree(opts?) -> model

Grows a tree by space colonisation and returns its model.

Branches grow into a crown of points (Runions et al. 2007), thickness by the pipe model (Shinozaki et al. 1964); bark tubes and leaf cards. The same fields give the same tree, made once. Place it with terrain.scatter{model = t}.
- `opts` (table, optional): The tree
- returns `model` (ModelId): For terrain.scatter or models.spawn

```lua
local oak = terrain.tree{crownTop = 9, crownRadius = 3.5, seed = 4}; terrain.scatter{model = oak, density = 0.6, spacing = 5}
```

## terrain.treeKit(opts) -> model

One of the kit's 56 low-poly trees (8 species x 7 seeds) as a model.

A tapered trunk, pruned branches and faceted leaf blobs, 800 to 1500 triangles, 3 materials (khy/TreeKit.h). The same species and seed give the same tree, made once. Place it with terrain.scatter{model = t}.
- `opts` (table): Which tree
- returns `model` (ModelId): For terrain.scatter or models.spawn

```lua
local birch = terrain.treeKit{species = "birch", seed = 3}; terrain.scatter{model = birch, density = 0.4, spacing = 6}
```

## terrain.unscatter(group)

Takes a scatter or grass group away again.

Every thing in it.
- `group` (integer): From scatter or grass

## terrain.virtualStats() -> stats

The virtual texture's pages, cache and memory while it draws from one; else nil.

{pages, capacity, wanted, missing, made, madeLastFrame, evicted, mipBias, texels, atlasMb, tableMb, compressed, mips, feedback}.
- returns `stats` (table|nil): The numbers, or nil
