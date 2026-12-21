# Terrain

Rolling hills, mountains and valleys for open levels: a heightmap you
make from a seed or a greyscale picture, then sculpt and paint while the
game runs. It is drawn in chunks that get simpler with distance, and it
collides like any other level geometry, so the player walks on it, balls
roll down it, rays hit it, AI creatures stand on it and `nav.build` finds
paths over it.

## From Lua

```lua
terrain.create{ size = 240, resolution = 257, height = 22, seed = 3, pos = Vec(0, -8, 0) }

terrain.flatten(Vec(0, 0, 0), 10, 0)        -- a level pad at height 0 (for a start, a house)
terrain.raise(Vec(-25, 0, 30), 14, 10)      -- a hill 10 m high, 14 m round
terrain.lower(Vec(40, 0, 0), 6, 3)          -- a dip
terrain.smooth(Vec(40, 0, 0), 8)            -- soften what's there
terrain.paint(Vec(5, 0, 8), 2.5, "dirt")    -- a path: layer by name or number (1-4)

local y = terrain.height(10, 20)            -- ground height at x 10, z 20
local spot = terrain.ground(Vec(10, 0, 20)) -- the same point, put on the ground
local up = terrain.normal(10, 20)           -- which way the ground faces
local steep = terrain.slope(10, 20)         -- degrees: 0 flat, 90 a wall
```

`terrain.create{...}` takes:

| Field | Default | Does |
|---|---|---|
| `size` | 256 | metres across (it is square) |
| `resolution` | 257 | heights per side; the spacing is `size / (resolution - 1)` (257 over 256 m = one height per metre). At most 1025 from scripts |
| `pos` | `Vec(0, 0, 0)` | the middle; its y is the lowest the land goes |
| `height` | 20 | metres from the lowest to the highest point |
| `seed` | 1 | the same seed makes the same land on every machine |
| `feature` | a quarter of the size | metres across the biggest hills |
| `octaves`, `roughness` | 5, 0.5 | layers of finer detail, and how much each adds (0.3 soft, 0.7 rocky) |
| `ridged` | false | mountain ridges instead of rolling hills |
| `island` | 0 (off) | an island: the coast this fraction of half the size from the middle (0.8 = four fifths of the way to the edge), wandering with the noise; past it the land falls to the lowest point (the sea bed: put `water.sea` above it), with a low strip of coast inside it for beaches |
| `plain`, `plainHeight` | 0, 0 | a level plain round the middle out to this fraction of half the size, `plainHeight` metres up (room for a town); the hills and mountains rise beyond it, high in some directions and hardly at all in others (valleys open to the sea), to `plainHeight + height` |
| `rim` | 0 (off) | the outer band, this fraction of half the size, eases down to the lowest point and runs level along the very edge, so the tile meets flat ground round it instead of ending in cut sides (put a `physics.ground` plane just under it, out to the horizon). about 0.45 for 24 m hills and 0.5 for 50-60 m land (a narrower band falls steeper than `rockSlope` and reads as a rock cliff) |
| `image` | none | a greyscale picture next to the scripts or in the game's folder (8- or 16-bit PNG and the rest stb_image reads): black is the lowest point, white `height` metres up |
| `flat` | false | no hills at all: sculpt it yourself |
| `layers` | grass, rock, dirt, snow | `{ {name = "grass", color = Vec(0.2, 0.32, 0.1)}, ... }`, up to four; each may also give `texture`, `scale`, `tint`, `roughness` (see Textured layers) |
| `rock`, `rockSlope` | true, 38 | slopes steeper than `rockSlope` degrees show layer 2 (rock), whatever was painted |

It returns true, or nil and the reason (a picture that isn't there).
Calling it again from the same script replaces the terrain.

- One terrain per game. The script that made it changes it; every script
  can read it (`height`, `normal`, `slope`, `ground`, `info`). Unloading
  that script takes it away, as with everything a script makes.
- Brushes fall off smoothly to nothing at their radius. `flatten` keeps
  the inner 60% exactly level and blends the rest. Its height defaults to
  the point's y.
- Sculpting shows at once. The collision follows a quarter of a second
  after the brush stops (and at least once a second while it goes on),
  so a script can sculpt every frame.
- `terrain.layer(layer, {name, color, texture, scale, tint, roughness})`
  renames, recolours or textures a layer (see Textured layers).
  `terrain.info()` gives `size`, `resolution`, `spacing`, `corner`,
  `centre`, `owner` and `holes` (how many hole samples). `terrain.remove()`
  takes it away.
- Holes (ENG-F76): `terrain.hole(pos, radius)` takes the ground away in a
  circle, for a cave mouth, a tunnel, a well or a basement; drawn and
  collided alike, so the player and anything else falls through.
  `terrain.hole(pos, radius, false)` puts it back. It returns how many
  hole samples there are. `terrain.isHole(x, z)` (or `(pos)`) says
  whether a point is over one. A hole sample takes away every triangle
  touching it (as Jolt's height field does), so the smallest hole is two
  cells across; its edge follows the grid. The collision changes at once.
  `height(x, z)` still answers inside a hole (the ground that was there).
- Keep it with the level (ENG-F75): `terrain.save("island")` writes
  `terrain/island.kkterrain` (every height, every painted weight, the
  layers and the rock rule; a 257-sample terrain is ~330 KB) and returns
  the path, with the holes and the layers' textures; `terrain.create{saved = "island"}` makes it again from that
  file, the game's own `terrain/` folder first (ship it there), then the
  one beside the game. Everything sculpted and painted comes back; `rock`
  and `rockSlope` given to create still override what was saved.

- Changed in the editor (19 Dec): the Scene tree's **Terrain (made by look.lua)** row shows `terrain.create`'s settings
  (place, size, detail, mountains...) in the Inspector; a change makes the land again and is kept with the scene
  (`editor_placed.json` "terrain"), winning over the script's numbers. `from = "data/land.json#/town1"` names the game's
  own data for them instead: the row edits that file. `terrain.info().from` gives it back. docs/EDITOR.md "The Terrain row".

**Worked examples:** the world algorithms showcase (`./khy demo worlds`, [demos/worlds_demo](../demos/worlds_demo/README.md)): `demos/worlds_demo/scripts/` scene_01_land.lua (noise, erosion, a river, biomes) and scene_05_farland.lua (terrain.stream).

## Erosion, rivers and biomes (ENG-F77, ENG-F83)

- `terrain.erode{droplets = 50000, seed = 1}` rains on the land: each drop
  lands at a random spot (the same for the same seed) and runs downhill,
  picking up soil where it speeds up and dropping it where it slows, so
  valleys cut in, ridges sharpen and slopes get fans of sediment at their
  feet (the droplet model of Beyer 2015). Optional: `lifetime` (steps a
  drop runs, 40), `inertia` (0.05), `capacity` (4), `erosion` and
  `deposition` (0.3), `evaporation` (0.01), `radius` (samples worn around
  a drop, 3). About a second for 100 000 drops on a 257-sample terrain;
  run it once after `terrain.create`, before placing things. Sediment a
  drop lays down (too heavy a load, or what it still carries when it stops)
  is spread over the same brush it wears with, so steep ridged land gets
  gullies and fans, not spikes; `radius = 5` smooths mountains further.
- `terrain.river{source = Vec(x, 0, z), width = 6, depth = 1.5, layer =
  "dirt"}` follows the steepest way down from the source to the terrain's
  edge, or to the first hollow it can't climb out of (a lake), and cuts a
  channel there: a flat bed `depth` under the ground that never runs
  uphill, banks easing back to the ground, the bed painted (`layer =
  false` paints nothing). Returns the river's points along its water line,
  for water, bridges or a path beside it.
- `terrain.biomes{seed = 1, scale = 0, blend = 0.15, {layer = "snow",
  height = {120, 1e9}}, {layer = "rock", slope = {40, 90}}, {layer =
  "grass", moisture = {0.4, 1}}, ...}` paints every sample by where it is:
  the rules in order, the first that fits wins, by `height` (world
  metres), `slope` (degrees) and `moisture` (0 dry .. 1 wet: smooth noise
  `scale` metres across, a third of the terrain by default, wetter in
  hollows and along channels). Ranges blend over `blend` of their width
  (an open-ended range such as `{120, 1e9}` counts only the part the land
  reaches, so 0.15 blends over 15 % of its relief) so biomes don't meet in
  hard lines; where nothing fits it is the first
  layer. Scatter with `layer = ...` then puts each biome's trees and rocks
  in it. Run it after erosion and rivers: it reads the final shape.

[games/biomes](../games/biomes/README.md) puts all of this together:
a meadow forest, an alpine valley and a desert, each eroded, cut by a
river, painted by biome and planted from Synty's NatureBiomes packs.

## Trees, rocks and bushes

`terrain.scatter` puts copies of a model over the terrain by rule: only
on a layer, only where it isn't too steep, only between two heights.

```lua
local pine = models.load("SM_Env_Tree_Pine_01")
local forest, n = terrain.scatter{ model = pine, density = 3, maxSlope = 25, scale = { 0.8, 1.5 },
                                   solid = 0.25, clear = { { pos = Vec(0, 0, 0), radius = 12 } } }
terrain.scatter{ model = models.load("SM_Env_Rock_01"), layer = "rock", density = 6, align = true }
terrain.scatter{ model = models.load("SM_Env_Bush_01"), layer = "dirt", density = 20, scale = 0.5 }
terrain.unscatter(forest)                  -- all of that group gone again
print(terrain.scattered())                 -- how many things in all
```

| Field | Default | Does |
|---|---|---|
| `model` | (needed) | a model from `models.load` |
| `density` | 1 | things per 100 m² where they're allowed (3 = a light forest) |
| `layer`, `minWeight` | anywhere, 0.5 | only where that layer is painted at least this much; thinner towards the edge |
| `maxSlope` | 30 | degrees |
| `minHeight`, `maxHeight` | any | world heights (trees below the snow line) |
| `scale` | `{0.8, 1.2}` | a random size between the two, or one number |
| `align` | false | lean with the ground (rocks, grass) instead of standing straight (trees) |
| `pos`, `radius` | the whole terrain | only inside this circle |
| `clear` | none | circles left empty: `{ {pos = Vec, radius = r}, ... }` (a start, a camp, a road) |
| `solid` | 0 | a trunk this many metres thick that blocks the player and bodies (capsule up the model's height) |
| `seed` | the group's number | the same seed puts everything in the same place on every machine |
| `max` | 5000 | at most this many in the group |
| `sway` | 0 | how much they bend in the wind (0 rigid: rocks; 0.2-0.4 trees and bushes; 1 grass) |
| `water`, `maxWet` | false, 0.05 | `water = true` also places them in rivers, lakes and on their wet banks (reeds, lilies); `maxWet` 0..1 for in between |
| `clump`, `clumpPull`, `clumpLook` | 0, 0.5, 0.5 | patches about `clump` metres wide (Voronoi cells, as Ghost of Tsushima's grass): `clumpPull` 0..1 draws each thing towards its patch's middle (bare ground between patches near 1), `clumpLook` 0..1 gives it its patch's facing and size, so a patch reads as one family of plants |
| `spacing` | 0 | at least this many metres between things of this group (a tree's crown, a boulder's width) |

- Water keeps scatter out (ENG-F87): `water.river` and `water.lake` mark the
  ground under them and up their banks wet (`bank` metres above the water,
  1 by default). Nothing is scattered there afterwards, and what was
  scattered there before the water came is taken away, so the order in a
  script doesn't matter. The wet ground is drawn dark and glossy (the
  player's "Wet banks and shallows" setting, `graphics.waterShore`).
- How fast a river runs: `water.river{flow = 0.6}` is the current down the
  middle on flat ground in m/s (faster down steep stretches, up to 2.5 times,
  and 40 % slower at the banks); a calm lowland stream runs 0.3 to 1 m/s.
  `waveSpeed = 0.3` is how fast its waves travel on their own, times the open
  sea's (the mesh's waves stand in for short ripples, which are slow; at the
  sea's speed they would run about 2 m/s across the current). `water.set(id,
  {flow = .., waveSpeed = ..})` changes both while the game runs. The player's
  "River flow speed" setting (`graphics.waterFlow`, 0 still to 2 twice) scales both.
- A lake in a light wind (G945): its waves are each at least 4.5 of the lake grid's cells long and cross at wide
  angles, so the grid can draw them all (one wave left alone reads as even light and dark bands across the lake from
  a low view, on a phone and a PC alike). Lakes also get small ripples drifting two ways, faded out from 25 to 70 m:
  `water.lake{ripples = 0.6}` (0 none .. 4), as rivers have (`ripples`, 1 by default).
- It returns the group's number and how many it placed. A game has at
  most 50,000 scattered things (`ScriptTerrain::maxScattered`). Each is
  an ordinary model instance, drawn instanced and culled outside the
  view by the model module.
- Sculpting moves what stands there with the ground (solid trunks too).
- Points come from a jittered grid (one per cell, anywhere in it), so
  things never pile up on each other and never line up in rows.

## Grass and wind

`terrain.grass` grows tufts of grass (made by the engine: thin tapered
blades, two-sided) that bend in the wind (ENG-F79):

```lua
terrain.grass{ layer = "grass", pos = player.pos, radius = 40, density = 400, height = 0.4 }
terrain.grass{ layer = "dirt", density = 80, height = 0.25, color = Vec(0.45, 0.42, 0.2) }  -- dry tufts
```

It takes `terrain.scatter`'s fields (the model aside) with grass defaults
(`density` 300, `max` 30000, `maxSlope` 40, leaning with the ground,
`scale` 0.7 to 1.3, `sway` 1), plus `height` (metres, 0.35), `color` and
`blades` per tuft (7). Each tuft gets a slightly different shade. 11,000
tufts over a 30 m circle draw in a few instanced calls.

Animals can eat it. `terrain.graze(x, z, radius, bite)` (or `(pos, radius,
bite)`) shortens every tuft within `radius` by `bite` of its height, down to
a stub (15%), and returns how much was eaten in whole tufts; the grass grows
back by itself, all of it in ten minutes (`ScriptTerrain::grassRegrowth`).
From C++: `ScriptTerrain::graze`, `grassAt(x, z, radius)` (how much stands
there) and `grazedCount()`. Only grass is eaten, never what
`terrain.scatter` placed. The crowd demo's deer, sheep and rabbits crop
their meadows with it ([WILDLIFE.md](WILDLIFE.md)).

Everything with `sway` above 0 bends in the wind
(`engine/shaders/wind_sway.glsl`): tips move most, roots stay, each plant has its
own phase so a field ripples instead of waving in step, and the shadows
move with them. The wind is the weather's when there is weather
(`weather.*`), else a light breeze; C++ sets it with
`ModelModule::setWind`. Sway only applies to instanced draws (two or more
copies of a model), which is what scattering makes.

## Textured layers (ENG-F76)

Each layer is a picture repeated over the ground, blended per pixel, the
way Terrain3D (MIT) does it: a control map holds every height sample's
four layer weights (what was painted, with rock on steep slopes), and the
terrain shader looks up the weights under each pixel and blends the
layers there.

- A layer without a `texture` shows a ground pattern made from its colour
  and its name: blades and dry patches for grass, cracked and banded
  stone for rock, pebbly soil for dirt, ripples for sand, drifts for snow,
  a mottled ground for anything else. Nothing to download.
- `texture = "textures/ground/grass.jpg"` (a path inside the game's
  folder) shows that picture instead, repeated every `scale` metres
  (default 4; rock 6) and multiplied by `tint` (default white).
  `texture = false` goes back to the pattern. Free CC0 ground photos:
  ambientCG (ambientcg.com, e.g. Grass001, Rock023, Ground054, Snow006;
  take the `_Color` map) or Poly Haven. A picture that can't be found is
  logged once and the pattern is shown.
- `roughness` 0 (wet, shiny) .. 1 (dry, dull): grass and dirt 0.9, rock
  0.8, snow 0.6.
- Height blending: the pictures' alpha (the patterns have one) is a
  height, so where two layers meet the higher one wins: stones poke out
  of the grass round them instead of fading into it. A picture without
  alpha blends by painted weight alone.
- Steep ground is textured from the side as well (triplanar), so cliffs
  don't smear; a second, larger lookup turned 37 degrees fades in and out
  over the land to hide the repeat.
- `terrain.look{textured = false}` draws the flat colours of before;
  `heightBlend` (0 = by weight only, default 0.5), `triplanar` (true) and
  `detiling` (0..1, default 0.6) tune the rest.
- Painting and sculpting update the control map at most ten times a
  second while the brush moves. The shadow pass, ray tracing and anything
  else that reads vertex colours still sees the blended layer colours.

## Virtual texture (ENG-F09)

A second way to draw the textured layers, beside the live blend above,
for big terrains: the layers are blended **once** into 128 px pages of
one huge texture that covers the whole terrain, and each pixel then reads
its page instead of every
layer from up to three sides with detiling. Pages are made on the GPU as
the screen wants them, finest near the camera; a fixed page cache keeps
the ones in view, and pages nobody looked at for a while make room. The
idea is Sean Barrett's sparse virtual textures, as Wicked Engine (MIT)
uses for its terrain.

```lua
terrain.look{ virtual = true }                 -- on (off by default: the live blend)
terrain.look{ virtual = true, texelsPerMetre = 64, liveSteepness = 1, bakesPerFrame = 24 }
local s = terrain.virtualStats()               -- nil while it isn't drawing from one
print(s.pages, s.capacity, s.missing, s.mipBias, s.atlasMb)
```

- `texelsPerMetre` (default 64, 1.6 cm a texel) is how sharp the virtual
  texture is up close; the whole terrain gets a power of two of pages at
  that sharpness, at most 1024 x 1024 pages (131072 texels a side). A
  512 m terrain at 64 is 256 x 256 pages.
- `liveSteepness`: from this steepness (1 - normal.y) the layers blend
  live instead. Default 1: never. The pages are baked with the same
  triplanar blend, so cliffs keep their side texture; only their sharpness
  drops (a texel seen from above covers about twice the ground on a 60
  degree slope, one mip). 0.45 (about 57 degrees) keeps cliffs as sharp as
  the live blend, at the cost of both on those pixels.
- `bakesPerFrame`: pages made a frame at most (1..63). Coarse pages come
  first, so a missing page shows a blurrier one for a frame or two, never
  a hole.
- Painting, sculpting, holes and layer changes make the pages they touch
  again when they're next seen; until then the old page shows. Changing a
  layer's look (`terrain.layer`, `terrain.look` options) remakes all of
  them over the next frames.
- The player's say (Settings > TEXTURES): **Virtual textures** off draws
  the live blend everywhere; **Virtual texture cache** (16 .. 256 MB,
  default 64) is the page cache. When the cache can't hold what the screen
  wants, the whole terrain steps down a mip (`mipBias`) instead of
  thrashing, and back up once there is room.
- How pages are kept, each its own option so they can be compared
  (`terrain.look{...}`, or `KHY_VT_MIPS`, `KHY_VT_COMPRESS`,
  `KHY_VT_FEEDBACK` from outside for benchmarks):
  - `virtualMips` (default on): every slot also holds a half-size copy, so
    the GPU's own trilinear blends a page with it. One table read and one
    atlas read a pixel instead of two of each, for 25% more memory a page
    (a 64 MB cache holds 676 pages instead of 900). Off: two pages blended
    by hand, as first built.
  - `virtualCompressed` (default off): pages are packed to BC3 on the GPU
    (`engine/shaders/vt_pack_bc3.comp`, van Waveren's fast DXT encoder) after
    they are made. A quarter of the memory and of the bytes read per
    sample: 64 MB holds 2809 pages. Slightly softer: low-contrast detail
    (veins in grey rock) loses some contrast, mean error about 1 of 255.
    Falls back to uncompressed where the GPU has no BC.
  - `virtualFeedback` 4 (default) or 8: one pixel in 16 or in 64 says
    which page it wanted. Pages stay protected from eviction for half that
    many frames.
- Needs a GPU whose fragment shaders can write buffers (as texture
  streaming does) and the Vulkan path; elsewhere, and with
  `KHY_VIRTUAL_TEXTURE=0`, the live blend draws; `KHY_VIRTUAL_TEXTURE=1` turns
  it on for a game that didn't ask, to compare the two. `KHY_VIRTUAL_TEXTURE_LOG=N`
  logs the cache every N frames.
- Shadows, ray tracing and anything that reads vertex colours are as
  before. A page holds colour and roughness (the layers have no normal
  maps yet).

## From C++

`khy::Terrain` (`khy/Terrain.h`) is the heightmap alone: `generate`,
`loadImage`, `raise`, `smooth`, `flatten`, `paint`, `heightAt`,
`normalAt`, `scatter` (the placements by rule), `hole`/`isHole`/
`collisionHeights` (heights with `RigidWorld::kHeightHole` in the holes),
`controlMap`, and `buildMesh` for a chunk's vertices.
`khy::terrainGroundPattern` makes a layer's pattern; `khy::VirtualTexture`
(`khy/VirtualTexture.h`) is the page table, page cache and feedback any
owner can bake its own pages into (`engine/shaders/terrain_vt.frag`,
`terrain_vt_bake.vert/.frag` are the terrain's, shipped with the engine);
`khy::TerrainLook`
(`engine/src/TerrainLook.h`) owns the control map, the layer textures and the
terrain shader (`engine/shaders/terrain.vert`, `terrain.frag`; a game that draws
terrain lists both with its shaders, or gets the flat colours). `khy::TerrainChunks`
decides which chunk is drawn at which detail. `RigidWorld::Shape::HeightField`
collides with exactly the triangles `heightAt` uses (each cell split on
the diagonal from (x, z) to (x+1, z+1), as Jolt does). `khy::ScriptTerrain`
puts the three together for Lua, and `ScriptModule::terrain()` hands it to
a game's C++.

## How it is drawn

- Chunks of 32 x 32 cells (more on terrains over 513 heights a side, so
  there are never more than 16 x 16), each its own mesh, drawn only when
  it's in view (and in the sun's shadow view). Nearby chunks use every
  height. From 48 cells away they use every 2nd, from 96 every 4th, from
  192 every 8th. A curtain (a skirt) hangs from every chunk edge,
  so neighbours at different detail never show a crack.
- A sculpted chunk is rebuilt at once. Chunks that changed detail as the
  camera moved are rebuilt nearest first, eight a frame. A new terrain is
  built whole on its first frame.
- Textured (above), or with `textured = false` coloured per height
  sample: the painted layers blended, rock on steep slopes, and a faint
  speckle. Normals always come from the full-detail heights, so far
  chunks are lit like near ones.
- A chunk with a hole in it is always built at full detail, so the hole
  keeps its shape far away; no skirt hangs inside a hole.

## Streaming a world without edges

`terrain.stream{...}` (ENG-F78) makes the ground out of tiles that load
around the camera and unload behind it, so a world can be far larger than
one heightmap (one tile is at most 2049 heights a side). Everything slow
happens on two worker threads: a tile's heights (from noise, or its
`.kkterrain` file) and every chunk mesh, including the ones re-cut when
the camera comes closer. The main thread only uploads finished meshes and
adds one height field per tile to the physics world.

```lua
terrain.stream{
  tile = 256, resolution = 129,           -- metres and heights per side of a tile
  seed = 4, height = 80, feature = 600,   -- the same noise options as terrain.create
  octaves = 5, roughness = 0.5, ridged = false, base = 0,
  files = "terrain/tile_{x}_{z}.kkterrain", -- optional: a sculpted, painted tile wins over the noise
  x = { -64, 63 }, z = { -64, 63 },       -- which tiles exist (32 x 32 km here)
  loadRadius = 300, unloadRadius = 380, requiredRadius = 150,
}
camera.range(1500)                       -- draw that far (the camera draws 100 m by default)
local info = terrain.streamInfo()        -- {loaded, loading, progress, ready, tiles = {...}}
local y = terrain.height(x, z)           -- nil where no tile is in yet
terrain.streamStop()
```

- Tiles from noise meet exactly: the noise is read at world positions with
  a fixed scale (not stretched to each tile's own lowest and highest point,
  as `terrain.create` does), so two tiles share their edge row of heights,
  and the normals along an edge look into the next tile: no seam in the
  light either. Tile (x, z) covers x * tile .. (x + 1) * tile metres.
- Far from the origin the noise stays smooth (it wraps its 256-cell period
  in double precision first; tested at 256 km out). Use
  `khy::OriginShifter` (docs/SCENES.md) for the rest of the world.
- `terrain.height`, `terrain.normal` and `terrain.ground` read the
  streamed tiles; sculpting, painting, erosion and scattering are for
  `terrain.create`'s single terrain (one or the other).
- Under `KHY_FIXED_DT` tiles land on the same frame every run (the main
  thread waits for a worker that is behind), so replays stay exact.
- C++: `khy::TerrainStream` (`khy/TerrainStream.h`) over a
  `khy::WorldStreamer`, with a `Sink` for the GPU and physics side;
  `Terrain::generateTile` makes one tile. Tests:
  `tests/test_terrain_stream.cpp`.

## Not yet

- Sculpting streamed tiles in the game (sculpt a tile with
  `terrain.create` and save it as its file).
- Layer normal and roughness maps (the pictures give colour only), and
  more than four layers.
- Multiplayer sculpting: every machine makes the same land from the same
  seed (or the same saved file), but sculpting is local. Sculpt from an
  `sv_` script and every player's copy won't follow yet.
- Grass blades drawn by the GPU (thousands per metre, swaying). Scatter
  places models, which is right for trees, rocks and bushes but not for
  grass. Scattered things don't sway in the wind yet either.

## Grown trees

`terrain.tree{...}` grows a tree and returns its model, to place with
`terrain.scatter{model = ...}` like any other model. Branches grow into a
crown of points that mark free space (space colonisation, Runions, Lane
and Prusinkiewicz 2007); each branch is as thick as everything it holds up
(the pipe model, Shinozaki et al. 1964); the bark is tubes along the
branches and the leaves crossed cards at the twigs. The same fields give
the same tree, made once; change `seed` for another tree of the same kind.

```lua
local oak = terrain.tree{crownTop = 9, crownRadius = 3.5, crownShape = 0.5, seed = 4}
local spruce = terrain.tree{crownBottom = 1, crownTop = 12, crownRadius = 2, crownShape = 0.1, up = 0.4}
terrain.scatter{model = oak, density = 0.6, spacing = 5, clump = 30, clumpPull = 0.4}
```

| Field | Default | What |
|---|---|---|
| `crownBottom`, `crownTop` | 2, 7 | where the crown starts and the tree's height (m) |
| `crownRadius`, `crownShape` | 2.5, 0.45 | widest radius; where it is widest (0 low like a spruce, 1 high like an umbrella) |
| `points` | 600 | free-space points in the crown: more gives a fuller tree |
| `influence`, `kill`, `step` | 2, 0.5, 0.25 | how far free space pulls a branch, how close fills it, segment length (m) |
| `up` | 0.15 | growth towards the sky; below 0 a weeping tree |
| `sides`, `leafSize` | 6, 0.35 | bark tube sides; leaf card size (0: bare) |
| `bark`, `leaves`, `seed` | brown, green, 1 | colours; the seed |

Trees that grow together (C++ `khy::growForest`) share the points, so
neighbours shape each other's crowns.

### The tree and bush kit: low-poly, ready made (G875, G940)

For the low-poly style and a phone's budget there is also a kit (khy/TreeKit.h): `terrain.treeKit{species, seed}`
gives one of 56 trees, 8 species x 7 seeds (oak, tall oak, birch, spruce, pine, willow, bushy, gnarled), 800 to 1500
triangles each (`maxTriangles`, 1400 by default). A spruce is stacked jagged cones round its stem and a willow hangs
long fringes from its leaf blobs; the others carry faceted leaf blobs on pruned branches. `leaves` and `bark` tint a
species to match another pack. `terrain.bushKit{style, seed, size}` gives a bush: round, hedge, flowering or wild.
The same arguments always give the same model; place them with `terrain.scatter{model = ...}`.

```lua
local birch = terrain.treeKit{species = "birch", seed = 3}
terrain.scatter{model = birch, density = 0.4, spacing = 6}
local hedge = terrain.bushKit{style = "hedge", seed = 2}
```
