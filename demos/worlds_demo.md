# World algorithms: every way Khymera builds worlds

One demo with a scene for each world-building algorithm and a few small
demos inside each scene (task 165). Each scene is one Lua file in
`scripts/`, written to be read: it is the worked example for its part of
the engine, and the docs point at it. The plan behind it, which technique
goes where and why, is [docs/PROCEDURAL_WORLDS.md](../../docs/PROCEDURAL_WORLDS.md).

| Scene | File | Small demos | Engine part |
|---|---|---|---|
| Heightfield land | `scene_01_land.lua` | noise hills (roughness), ridges worn by rain, island and river, biomes | `terrain.*`, [TERRAIN.md](../../docs/TERRAIN.md) |
| Voxel field | `scene_02_voxels.lua` | dig and build, blocks (greedy meshing), chunks shown by posts, 0.5 m vs 0.25 m | `voxel.*`, [VOXELS.md](../../docs/VOXELS.md) |
| Marching cubes | `scene_03_marching.lua` | blobs in empty air, caves with torches, one field through all four meshers | `voxel.*` smooth mesher |
| Dual contouring | `scene_04_dual.lua` | sharp vs smooth ruin, the bias (0, 0.05, 0.6), a sharp ruin standing in soft hills | `voxel.*` sharp mesher |
| Far land | `scene_05_farland.lua` | tiles round the camera, flying 10 km, ridged mountains drawn to 4 km | `terrain.stream` |
| WFC: tiles | `scene_06_wfc_tiled.lua` | corridors with a path constraint (pick rule), land kinds filling in decision order, hex, 3D blocks | `wfc.*`, [WFC.md](../../docs/WFC.md) |
| WFC: from a sample | `scene_07_wfc_sample.lua` | rooms from a drawn example (N 3 or 4), N 2 vs N 3, as drawn vs turned | `wfc.*` overlapping model |
| Dual-grid kits | `scene_08_kits.lua` | noise corners (threshold), paint corners, terraces from corner heights | reference for phase P6 (`KitPlacer`) |
| Dungeon | `scene_09_dungeon.lua` | stage by stage (`stopAfter`), dressed with POLYGON_Dungeon and torches, loops 0 vs 1, the WFC dungeon | `gen.*`, [WORLD_GENERATORS.md](../../docs/WORLD_GENERATORS.md) |
| Building grammar and city | `scene_10_city.lua` | floor plans, facades by module role, the town | `gen.*` "city" (task 156) |
| Deformable zones | `scene_11_deform.lua` | a dig zone inside a fixed world, brittle walls (stone, glass, wood), a tower that holds itself up | `voxel.*` zones, `breakable.*`, [BREAKABLES.md](../../docs/BREAKABLES.md) |
| One world | `scene_12_one_world.lua` | the stages in the plan's order on one land: eroded hills, a river, a generated town on its flattened pad, a cave in the hill, our trees and bushes on the grass only, a bonfire and fog | `house.generate`, `voxel.create{ground = "terrain", holes = true}`, `terrain.treeKit`/`bushKit`, [PROCEDURAL_WORLDS.md](../../docs/PROCEDURAL_WORLDS.md) "Where it stands" |

`scripts/worlds.lua` is only the frame: it builds one small demo at a
time, takes everything it made away before the next (models, bodies,
lights, sounds, effects, voxel worlds, breakables, the terrain, worker
jobs), and draws the panel, the prompts and the camera. Every demo opens
in its overview from above; interact walks it with the starter game's
player.

Around the algorithms, the rest of the engine: the player with its
animations, moods (a day for most scenes, night for the dungeon), Kees's
recorded sounds through the sound library (meadow, wind, water, cave
drips, town, fire, dungeon music, digs, breaking stone, glass and wood),
Synty trees, rocks, plants, dungeon pieces and city street props,
particle effects (torches, campfires, dust, explosions), point lights,
Jolt for the player, every voxel chunk, the walls and the breakables.

## Run it

```bash
cd build/bin
./khy demo worlds
KHY_ASSETS_DIR=~/Synty ./khy demo worlds    # the Synty packs, when not in assets/synty
KHY_OPTION_SCENE=dungeon KHY_OPTION_DEMO=2 ./khy demo worlds
```

Options (developer builds, `KHY_OPTION_<NAME>`): `SCENE=<name>` (land,
voxels, marching, dual, farland, wfc tiled, wfc sample, kits, dungeon,
city, deform), `DEMO=<n>`, `SEED=<n>`, `WALK=1` (start walking, not in the
overview), `TOUR=<seconds>` (every small demo in turn, each one's action
once halfway; logs `worlds tour: ...` and `worlds tour: done`, then the
window closes by itself, `khy.quit`; the benchmark suite uses `TOUR=4`),
`ONLY=<scene>` (the tour of one scene), `STAY=1` (the window stays open
after the tour), `RESUME=1` (open on the scene and demo left last time;
without it the demo always opens on 1/12, land).

## Controls

The controls every demo shares (`docs/INPUT.md` "Demo controls"); the bar
at the bottom shows what each button does now.

| What | Controller | Keyboard and mouse |
|---|---|---|
| the next / previous algorithm | RB / LB | Tab / ` |
| the next / previous small demo, or pick one | d-pad right / left | X or Q / Z, 1-9 |
| the same seed again | | the demo's number key |
| a new seed | hold Y | R |
| the demo's own action (the bar names it) | X | F |
| overview camera / walk | Y | E |
| dig where you look (voxel scenes); with aim: build | R2 (L2 + R2) | left click (right + left) |
| walk, camera, sprint, jump | left stick, right stick, click left stick, A | WASD, mouse, Shift, Space |

## The editor

Every small demo opens in the editor (F2) like any game. What each one
made shows in the views that own it: View, Voxels lists every voxel world
with its cost and every setting (mesher, cell, seed, caves, the bias;
Regenerate keeps the digs; Copy as Lua); View, Wave Function Collapse
shows each solved grid ("worlds: corridors", "worlds: land" ...) with its
tiles and rules; the terrain, lights, effects, sounds and bodies are in
the scene tree and inspector. Save a scene's Lua file while the demo runs
and it reloads (the demo you are on is built again).

## How to add a scene or a small demo

1. Copy the closest scene file. A scene is a table in
   `shared.worldScenes[<order>]` with `name`, `title`, `algorithm`,
   `docs` and a list of `demos`.
2. A small demo is `{ name, about, build = function(ctx) ... end }`. Make
   everything through `ctx` (`ctx.voxel`, `ctx.terrain`, `ctx.put`,
   `ctx.box`, `ctx.light`, `ctx.fx`, `ctx.sound`, `ctx.wfc`, `ctx.gen` ...)
   so the frame can take it away again.
3. `ctx.view(pos, look)` is its overview, `ctx.start(pos)` where the
   player starts, `ctx.use(label, fn)` its action, `ctx.stat(key, text)` a
   line on the panel, `ctx.memo` what an action changed (kept when the
   demo is built again with `ctx.rebuild()`).
4. Heavy work goes to workers (`ctx.wfc`, `ctx.gen`, voxel worlds fill on
   their own) and many pieces through `ctx.later(fn)` (48 a frame), so a
   frame never waits.

## Not yet

- Geometry clipmaps (phase P4): the far land scene uses today's streamed
  tiles with chunk LOD; its "level colours" and "transition band" demos
  come with P4.
- Transvoxel seams between voxel detail levels (P2), octree simplification
  for dual contouring (P3).
- The kit scene draws its pieces as boxes cut to the corner case; the C++
  `KitPlacer` with measured Synty modules and WFC picking variants is P6.
- The city scene draws the buildings' modules as boxes in their role's
  colour; the textured town is the crowd demo (`./khy demo crowd`).
- Bending metal as an FEMFX patch (P8) needs the FEMFX build; the deform
  scene's pieces are rigid (every build has them).

Without the Synty packs or the sound library the demo still runs: plain
shapes, no sounds, and the log lists what is missing.
