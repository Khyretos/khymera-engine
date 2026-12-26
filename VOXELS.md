# Voxels

A voxel world is ground made of points instead of a height per spot, so it
can have what a heightfield can't: caves, tunnels, ledges and overhangs,
cut-stone walls with sharp corners, and ground the player digs into and
builds on. The heightfield terrain stays the land; voxels fill only the
places it can't (docs/PROCEDURAL_WORLDS.md, phase P1).

**Worked examples:** the world algorithms showcase (`./khy demo worlds`, [demos/worlds_demo](../demos/worlds_demo/README.md)): `demos/worlds_demo/scripts/` scene_02_voxels.lua, scene_03_marching.lua and scene_04_dual.lua (dig zones: scene_11_deform.lua).

It is part of the engine (task 164): `khy/VoxelField.h` and
`khy/Isosurface.h` in C++, `voxel.*` in Lua ([the API](api/lua/voxel.yaml)),
the Voxels view in the editor, and the voxel demo
([demos/voxel_demo](../demos/voxel_demo/README.md)).

```lua
local w = voxel.create{ pos = Vec(-16, 0, -16), size = Vec(32, 16, 32),
                        cell = 0.5, caves = 0.6, overhang = 0.4, deformable = true }
hook.Add("Think", "dig", function()
  if voxel.ready(w) and input.pressed("fire") then
    local p = voxel.ray(w, camera.position(), camera.forward(), 8)
    if p then voxel.dig(w, p, 1.2) end
  end
end)
```

## How it works

**The field.** Points sit `cell` metres apart (0.5 m by default). Each
point keeps 2 bytes: how far it is from the surface (a signed distance in
sixteenths of a cell, negative inside the ground) and a material. Points
come in chunks of 32 x 32 x 32; a chunk that is all air or all ground keeps
no points at all, so caves and hills cost memory only where the surface is.

**The recipe.** A world is made from a recipe, so the same seed makes the
same world on every machine, and a different cell size makes the same
world finer or coarser. Following Geiss (GPU Gems 3, ch. 1), the ground is
the height above a ground plane plus 3D noise: the noise turns slopes into
ledges and overhangs (`overhang`). The plane is the terrain's heights
(`ground = "terrain"`) or noise hills. Tunnels are where two independent
noise fields are both near zero (`caves`): the zero sets of two smooth
fields cross along curves, which wind like tunnels. Boxes add solid stone
or carve rooms and doorways (`blocks`). At the sides of the box the ledges
and caves fade out (`edge`) and the ground can sink a little under the
terrain around it (`sink`), so the join can't be seen.

**Fixed, except where it may change.** The world is made on the workers at
the start. After that it changes only inside its `deformable` zones. A dig,
build, paint or smooth is a sphere or a cube; it changes the points on the
main thread (a fraction of a millisecond) and meshes only the chunks it
touched again, on the workers. Every edit is kept in world units, so
`voxel.regenerate` can remake the world at another cell size and replay
the holes on top.

**The meshers.** Each chunk is turned into triangles by one of four:

| Mesher | For | How |
|---|---|---|
| `smooth`: marching cubes | soft ground, hills, caves | a triangle fan per cube from a table of the 256 corner cases. The table is built at start-up from marching squares on the cube's six faces (no copied table) |
| `sharp`: dual contouring | cut stone, bricks, walls | one vertex per cell, placed where the surface's planes meet (a QEF solve), pulled a little to the middle (`bias`) so it never overshoots; flat faces |
| `nets`: surface nets | smooth, fewer triangles | one vertex per cell at the middle of its crossings |
| `blocks`: greedy cubes | a block look | the faces of solid cells, merged into big rectangles |

Each chunk reads its 32 points plus two more on each side, and builds
vertex positions from whole-number point coordinates plus a fraction, so
neighbouring chunks agree to the last bit: no cracks.

**Drawing and collision.** A finished chunk becomes one mesh (lit,
shadowed, vertex colours per material, a steep face of grass shows its
soil) and one static Jolt mesh body whose physics material is the chunk's
most common one. A few chunks a frame (`uploadsPerFrame`, 6) so no frame
takes long.

## What it costs

Measured in the cloud (GCC 13, 4 threads, `Voxels.QuarterMetreCostsAboutFourTimesNotEight`
prints these); soucouyant's numbers are in the task 164 test sheet.

| A 64 x 32 x 64 m hill | 0.5 m | 0.25 m |
|---|---|---|
| fill | 19 ms | 82 ms |
| mesh (all chunks, worker time) | 14 ms | 64 ms |
| field memory | 2.8 MB | 7.3 MB |
| triangles, no caves | 62 488 | 207 542 |
| triangles, with caves | 129 922 | 477 842 |

0.25 m is about four times the triangles and time of 0.5 m for detail
mostly seen up close, which is why 0.5 m is the default. Memory grows less
than eight times because the empty and full chunks still cost nothing.

How close each mesher gets to a box's true corner (`Voxels.SharpKeepsTheCornersOfABox`):
sharp 0.19 m, nets 0.24 m, smooth 0.28 m at 0.5 m cells. Sharp keeps
corners best; it isn't exact because its normals come from the sampled
field's slope, which is smeared right at a corner.

## In the editor

View, Voxels (or the command `view.voxels`; it opens by itself the first
time a game makes a voxel world). For every world: chunks, fill and mesh
time, memory, triangles, and the last dig's cost. The mesher swaps at once;
the recipe (cell size, seed, caves, ledges, hills, edges, layers) changes
with Regenerate, with or without the edits so far; material colours and
sharpness; Copy as Lua gives the `voxel.create` table. The shared settings
(chunks a frame, colour wobble, steep slope, roughness, collision) are at
the top.

## Far ground

Smooth worlds can draw far chunks from fewer points (`khy/VoxelLod.h`, phase P2 in
docs/PROCEDURAL_WORLDS.md). A chunk farther than the "far ground" distance from the
camera is meshed from every 2nd point (32 points a side become 16 cells: about a
quarter of the triangles), twice as far from every 4th, up to the levels setting.
Neighbours differ by one level at most. Where a coarse chunk meets a finer one, a thin
strip of transition cells joins them (Eric Lengyel's Transvoxel algorithm, 2010): its
finer side gets exactly the vertices the finer chunk makes there, and the coarse
chunk's outer cells move in by half a cell to make room, so the ground stays closed
with no crack and no skirt. While it is on, every chunk of a smooth world is meshed
this way (Lengyel's marching cubes tables, so both sides of every join agree); off,
the usual marching cubes again. Four times a second the levels are worked out from
the camera, and changed chunks are meshed again on the workers (16 at most per
check), from a copy of their points, so digging meanwhile is safe.

- Editor: Voxels panel, "Far ground coarser from" (metres, off) and "Far ground levels".
- Lua: `voxel.farGround(60, 2)`; `voxel.farGround(0)` turns it off.
- Tests: tests/test_voxel_lod.cpp (no open edge where a coarse block meets one or two
  finer ones, the faces point out, a ball keeps its volume, a quarter of the
  triangles) and `ScriptVoxels.FarGroundIsCoarserAndComesBack`.
- Collision uses the same mesh: far chunks collide with the coarser ground.

## On the terrain: holes and shared layers

A world with `ground = "terrain"` follows the terrain's heights; two more settings make
it one ground with the terrain round it (phase P2 in docs/PROCEDURAL_WORLDS.md).

**Holes, one owner per spot.** With `holes = true` the terrain gives way where the world
owns the ground: every terrain sample halfway into the edge fade (inside the box less
half of `edge` on each side, or inside `round - edge / 2` for a round world) becomes a
hole (`Terrain::cutArea`), so caves and digs open to the sky and the player walks on the
voxels; the terrain's collision goes there too. Halfway in, the voxel ground is at most
half of `sink` under the terrain's heights, so the terrain's cut rim lies just over it
and nothing shows through the join. The cut waits until the world is drawn (no hole with
nothing under it), is put back while the world is made again (`voxel.regenerate`) and
cut again after, and is undone when the world is removed or its script goes. Only the
samples it took come back (`Terrain::fillSamples`): holes a script or the brush made stay.

**Shared layers.** A material can name one of the terrain's layers, `layer = "grass"`.
Then it is drawn like that layer: the same texture, tint, scale, height blending and
detiling as the terrain round it (terrain_layers.glsl, the same code), always from the
sides too (triplanar: caves have walls and roofs). The mesh carries each vertex's layer
in its uv as a corner of a square (`ScriptVoxels::layerUv`), so between two materials
the weights blend smoothly across a triangle (voxel_ground.frag). A chunk is drawn this
way when every vertex in it has a layer; otherwise, and before the terrain's textured
look is ready, it shows the materials' colours (the colours stay on the vertices). A
material's `steep` substitute uses its own layer, so steep grass shows the dirt layer.

- Editor: Voxels panel, "Cut the terrain over it" per world (with how many samples it
  cut), "Looks like" per material (its colour, or one of the terrain's layers), and how
  many chunks are drawn with the terrain's layers.
- Lua: `holes = true` and `materials = { { name = "grass", layer = "grass" }, ... }` in
  `voxel.create`; `voxel.holes(w, false)` puts the terrain back.
- Tests: `Terrain.CutAreaTakesOnlyGroundAndFillPutsBackOnlyThat`,
  `ScriptVoxels.HolesCutTheTerrainOnceReadyAndPutItBack`,
  `ScriptVoxels.MaterialsBorrowTheTerrainsLayers`.
- The voxel demo's hill uses both.

## Not yet

This is the first round (Kees: an initial implementation, worked out more
later). Later phases in docs/PROCEDURAL_WORLDS.md: clipmaps for far terrain, textures for
worlds that don't stand on a terrain (a material table of their own), navmesh per
chunk, streaming, and a GPU fill.

## Sources

Learned from, reimplemented; no code or tables copied, except Lengyel's Transvoxel
tables (MIT, engine/src/TransvoxelTables.inc, third_party/LICENSES/Transvoxel-MIT.txt).

- Lengyel, E. 2010. Voxel-Based Terrain for Real-Time Virtual Simulations (PhD thesis, UC Davis):
  the Transvoxel algorithm. https://transvoxel.org/

- Lorensen, W. E. and Cline, H. E. 1987. Marching Cubes. SIGGRAPH.
- Bourke, P. 1994. Polygonising a scalar field (corner and edge numbering).
- Ju, T., Losasso, F., Schaefer, S. and Warren, J. 2002. Dual Contouring of Hermite Data. SIGGRAPH.
- Schaefer, S. and Warren, J. Dual Contouring: "The Secret Sauce" (the mass-point bias).
- Gibson, S. 1998. Constrained Elastic Surface Nets.
- Lysenko, M. 2012. Meshing in a Minecraft game (0fps.net): greedy meshing.
- Geiss, R. 2007. Generating Complex Procedural Terrains Using the GPU. GPU Gems 3, ch. 1.
