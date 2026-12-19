# Procedural worlds: each technique in its place, working as one

The plan for making grand worlds (task 163, 2026-11-15). No engine code yet: the phases in section 7
build it. Lesson: `world/each-technique-in-its-place` (`tools/lessons/lessons.py show world/each-technique-in-its-place`).

**Built on:** `khy/Terrain.h` ([TERRAIN.md](TERRAIN.md)), `khy/VoxelTets.h`, `khy/Breakables.h`
([BREAKABLES.md](BREAKABLES.md)), `khy/VoronoiFracture.h`, `khy/FracturePattern.h`, the WFC module
(`khy/Wfc.h`, task 162) and the procedural city (156). The papers and links are listed in section 10.
Some sources were not read in full (the three WFC talks, a gist and a few ML project pages); their
notes are marked *(from memory)*.

**Numbers:** every millisecond figure for soucouyant (9800X3D, RX 9070 XT) is **my estimate** unless it
says *measured*. Phase P1 turns the first ones into measurements.

---

## 1. The short answer

- **One world, one truth per scale.** The world is a *stack of layers*, each made by the technique that
  is best at it, and each layer reads the one below it instead of being made on its own:
  1. **Recipe** (data): seed, regions, which zones are modifiable and how.
  2. **Land** (heightfield, what we already have): hills, erosion, rivers, biomes. Cheap and huge.
  3. **Volume** (sparse voxel field: distance + material per cell): only where the land is not a
     heightfield: caves, overhangs, cliffs, arches, dungeon carve-outs, and every zone marked diggable.
  4. **Surface** (meshes made from the volume): marching cubes for soft ground, dual contouring for
     sharp stone and blocks, greedy blocks for a block look. Transvoxel joins between detail levels.
  5. **Structures** (kit pieces): WFC (162) and the building grammar (156) place Synty pieces for
     buildings, cavern walls and dungeons, *on the shape the volume decided*.
  6. **Deformation** (only where the recipe says so): voxel edits re-mesh a chunk; brittle pieces
     fracture (144); bendy things wake up as a FEMFX patch, then sleep.
- **Cohesion comes from three shared things**, not from any one algorithm: one coordinate grid
  (chunks line up with clipmap levels, kit modules line up with voxel cells), one material id table
  (a voxel's material, a terrain layer and a kit piece's surface use the same ids and the same
  world-space texturing), and one seed tree (each stage and chunk gets `hash(worldSeed, stage, chunk)`,
  so any piece can be made again on its own and online clients agree).
- **Generate at start, then the world is fixed.** Generation runs on workers at load (or ahead, while
  streaming). During play only the zones marked deformable change, and only in their own way.
- **Kees's seam gripe** has a full answer in section 5: the walls' brick now runs on over the joints
  (156f, queued); the rest is world-space texturing, shared normals at joints, corner/trim pieces,
  dual-grid placement and merging pieces per chunk.
- **ML papers:** research notes only (section 9). Several give a classic idea we *can* use (seam-aware
  part assembly, coarse-voxels-plus-detail, convex decompositions for collision); none ship at runtime.

## 2. The technique map: which technique goes where

Research rule: **default** if better in speed and look, **option** if better in one, **skip** if neither.

| Where in the world | Technique | Verdict | Why this one here | Sources |
|---|---|---|---|---|
| Big open land, far land | Heightfield (`khy::Terrain`): noise, erosion, rivers, biomes | **Default** (exists) | 4 B per sample, collides as a Jolt heightfield, erosion already works | docs/TERRAIN.md; Beyer 2015 |
| Land LOD past ~1 km | **Geometry clipmaps**: nested n×n rings around the camera, toroidal updates, transition blend | **Default** for big worlds; today's 32×32 chunks + skirts stay for small ones | Constant triangle count, no pops (morph in the transition band), GPU-friendly | Losasso & Hoppe 2004 |
| Caves, overhangs, arches, cliffs | Sparse **voxel field** (signed distance + material) in 32³ chunks, only where needed | **Default** for volumes | A heightfield can't hold a cave; a field can hold anything and edits are trivial | GPU Gems 3 ch. 1 (Geiss 2007) |
| Soft ground made from the field (dirt, sand, caves) | **Marching cubes** (Bourke tables, consistent ambiguity choice) | **Default** | Simplest, fastest, easiest on the GPU; organic shapes don't need sharp edges | Lorensen & Cline 1987; Bourke 1994 |
| Cracks between field detail levels | **Transvoxel** transition cells (one cell strip per changed face) | **Default** with marching cubes | Crack-free LOD for MC without changing the main cell code | Lengyel 2010 |
| Carved stone, built blocks on smooth ground, ruins | **Dual contouring** (Hermite data, QEF solved by QR, mass-point bias; octree simplification) | **Default** where the material asks for sharp edges | Keeps 90° edges and corners MC rounds off; octree collapse is its LOD | Ju et al. 2002; Schaefer & Warren "secret sauce"; yycyyc/Smooth-Terrain-with-Blocks |
| Same, when DC's non-manifold cases or LOD cracks bite | **Cubical marching squares** (cube → 6 faces of marching squares, sharp features per face) | **Option** (later) | Crack-free adaptive and sharp, but more code; we take it only if DC needs it | Ho et al. 2005; metalisai/Aviz.Cms |
| Cheap smooth preview / far volume | Naive **surface nets** | **Option** | Half the code of DC, smooth, nearly free; no sharp edges | Gibson 1998 |
| Block look (164 demo, Terraria-style 2D/3D) | **Greedy meshing** of solid cells | **Default** for the block look | Fewest triangles for boxes, trivial to edit | (classic; 0fps "Meshing in a Minecraft game" 2012) |
| Tiny detailed voxel things (debris, magic effects) | **Ray-marched brick map / SDF grid** (no mesh) | **Option** | Great for millions of tiny voxels, but it skips our raster materials, shadows and LODs | JorisAR/GDVoxelPlayground; Söderlund JCGT 2022 |
| Generating the field on the GPU | Compute-shader density + MC | **Option** (P8) | 10-50× faster generation; CPU path stays the truth for tests and physics | GPU Gems 3 ch. 1 |
| Buildings, streets, rooms | **Building grammar** (shape grammar: lots → masses → floors → facades) + floor plans | **Default** (156) | Readable, rule-driven, matches Synty kits | Müller et al. 2006; Merrell et al. 2010; Lopes 2010 |
| Facade detail, room clutter, town blocks | **WFC** simple tiled + overlapping (162) | **Default** | Local rules give variety without seams in the pattern | Gumin 2016; DeBroglie; marian42 |
| Cavern walls, cliff dressing, wall kits on terrain | **Dual-grid WFC**: modules sit on cell *corners*, chosen by the 8 corners' solid/empty pattern (marching-cubes cases), WFC picks the variant | **Default** for kit-dressed volumes | The voxel field decides the *shape*, WFC only the *look*, so walls always follow the land | Stålberg, Bad North (EPC 2018); Townscaper |
| Dungeons | **Graph first** (rooms + loops + locks/keys), then rooms laid out, then WFC inside rooms; carved into the field | **Default** | A graph guarantees it is playable; WFC alone makes noise, not level design | Dormans 2010; Bucklew (Caves of Qud) GDC 2019; Hendrikx 2013 survey |
| City layout (blocks, lots) | Street graph + lots (156); learned layouts as research | **Default** (156) / research | GlobalMapper and COHO show arbitrary-shaped blocks; their *output representation* (lots as a graph) is the idea we keep | He & Aliaga 2023, 2024 |
| Land broken by an explosion | **Voxel edit** (subtract a crater sphere; size from the Hahn estimate) | **Default** in diggable zones | The world keeps one truth: the field. Re-mesh one chunk | [BREAKABLES.md](BREAKABLES.md), task 144 |
| Brittle placed pieces (walls, glass) | Voronoi / Müller patterns (144) | **Default** (exists) | 0.7-3 ms a hit *measured (cloud)* | Müller et al. 2013; Hahn & Wojtan 2016 |
| Things that bend (steel, cars, doors) | **FEMFX patch**: wakes on a hit, tets straight from voxel cells (`voxelizeToTets`), bakes the dent back, sleeps | **Default** for bendy, in deformable zones | A whole FEM world doesn't fit any PC; a patch does | femfx-worlds research, P2 |
| Whole world as FEM | — | **Skip** | Petabytes at 10 cm (the FEMFX worlds research) | |
| Runtime ML (NeRF, IM-NET, BSP-Net, …) | — | **Skip** at runtime | Research notes, section 9 | |

## 3. How the pieces hand data to each other

```
WorldRecipe (seed, regions, zones + deform modes, material table, rules)
   │  seed tree: hash(worldSeed, stage, chunk)
   ▼
[1] Land: Terrain heightfield ──► erosion / rivers / biomes ──► material weights per sample
   │        (heights + materials are SAMPLED by the field, never copied)
   ▼
[2] Volume: VoxelField chunks exist only where a region needs them
   │     distance(p) = min/max CSG of: (y - terrainHeight(x,z)), cave noise, dungeon carve boxes,
   │                   tunnels along graph edges, building footprints (pads)
   │     material(p) = terrain layer at that spot, strata by depth, ore noise
   │     the heightfield gets HOLES where a volume chunk takes over (one owner per spot)
   ▼
[3] Surface: per chunk, mesher chosen by the chunk's material class
   │     soft → MC (+Transvoxel), sharp → DC, block → greedy; triplanar material, world-space
   │     output: render mesh + Jolt mesh shape + nav input, all from the same triangles
   ▼
[4] Structures read the field, not the other way round:
   │     dual-grid WFC asks the field "which corners are solid?" → kit module per corner pattern
   │     building grammar asks "where is flat ground?" → lots; it writes a pad (CSG flatten) into
   │     the field BEFORE meshing, so a house never floats or sinks
   │     dungeon graph → room boxes + tunnels written as CSG subtracts → WFC dresses the walls
   ▼
[5] Bake: merge static pieces per chunk (one draw, welded joints), build hulls, nav mesh, LODs
   ▼
[6] Play: world fixed. Deformable zones only:
         VoxelEdit zone: edit → field (integer, replayable online) → re-mesh that chunk on a worker
         Fracture piece: hit → pattern cut (144) → rubble; optional crater written to the field
         FEM patch: hit → tets from voxel cells → FEMFX → settle → dent baked into mesh + field
```

Rules that keep it cohesive:
- **Order of writing:** land, then carve (caves, dungeons), then pads (buildings), then mesh, then
  dress (kits). Nothing earlier reads something later. Every stage is a pure function of the recipe
  and the stages before it, so the same seed gives the same world (tested per stage).
- **One owner per spot.** Each world cell is owned by exactly one of: heightfield, volume chunk,
  structure. The boundaries are where seams would appear, so they are handled once, in the owner
  hand-over code (terrain holes + volume samples the same height function; kit pieces sit on pads).
- **One grid.** Voxel cell size divides the kit module (Synty town module 2.5 m × 3 m: cell 0.5 m,
  or 0.25 m in fine zones; chunk = 32 cells = 16 m). Clipmap level k has spacing `cell × 2^k`, so the
  far land lines up with the near chunks.
- **One material table** (`materials.json`): id → name, albedo/normal/ORM textures, triplanar scale,
  physics material (friction, break preset), sound set, and "sharp" flag (picks DC). Terrain layers,
  voxel materials and kit surfaces all point into it. That is what stops a cave mouth looking different
  from the hill above it.

## 4. Module boundaries (Lego bricks)

Each brick is a CMake target that can be left out (`KHY_WITH_<NAME>`), with a C++ API, a Lua API and
an editor view, like WFC in 162. Pure-function bricks (field in → mesh out) have no renderer or
physics dependency, so they are testable headless.

| Brick | Holds | Depends on | Status |
|---|---|---|---|
| `khy/Terrain` | heightfield, erosion, rivers, biomes, scatter, chunk LOD + skirts | core | **exists** |
| `khy/WorldRecipe` (new) | seed tree, regions, zones, deform modes, material table, stage runner (workers, cache to `.kkworld`) | core, jobs | P5 |
| `khy/VoxelField` (new) | sparse chunks, distance + material (`int8` quantized distance, `uint8` material = 2 B/cell; 32³ chunk = 64 KB raw, much less with all-solid/all-empty chunks), CSG ops, noise, sample terrain, integer edit log | core | P1 |
| `khy/Isosurface` (new) | `marchingCubes`, `transvoxel`, `dualContour` (+QEF), `surfaceNets`, `greedyMesh`, later `cubicalMarchingSquares`; all `(FieldView) → MeshData` | core | P1-P3 |
| `khy/VoxelWorld` (new, runtime) | chunk streaming, re-mesh queue with a per-frame budget, render + Jolt shapes + nav per chunk | VoxelField, Isosurface, renderer, physics | P1 |
| `khy/Clipmap` (new, renderer) | geometry clipmap rings for `Terrain` | Terrain, renderer | P4 |
| `khy/Wfc*` | WFC solver, models, recipes | core | **exists** (162) |
| `khy/KitPlacer` (new) | dual-grid corner-pattern → module table, kit sockets, seam tools (weld normals, world UVs, merge per chunk) | Wfc, VoxelField, assets | P6 |
| `khy/BuildingGrammar` (moves out of crowd_demo) | TownGrammar, FloorPlan, TownRules, TownValidate | Wfc, KitPlacer | after 156 |
| `khy/Dungeon` (new) | mission graph, room layout, carve into field, WFC dressing | Wfc, VoxelField, KitPlacer | P7 |
| `khy/DeformZones` (new) | zone flags; bridges to VoxelWorld edits, Breakables/fracture, FEMFX patches | VoxelWorld, Breakables, FEMFX (optional) | P8 |

No ECS rewrite: these are systems and data types next to what we have.

## 5. Seams: the full answer to "you can see seams between placed walls"

A seam shows when one of five things breaks at a joint. Each has its fix:

| What breaks at the joint | Fix | Where | State |
|---|---|---|---|
| The texture pattern starts again | UVs from the position in the piece, scale rounded to whole repeats per module | 156f | **queued on PC** |
| UVs differ between unlike pieces | **World-space / triplanar** texturing for tiling surfaces (walls, floors, rock, voxel ground), same material id = same pattern everywhere | KitPlacer + voxel shader | P6 (voxel side P2) |
| Lighting jumps (two normals on one edge) | **Weld normals** at coincident joint vertices when pieces are merged per chunk | KitPlacer bake | P6 |
| Hard 90° line where pieces meet | **Corner, trim and cap pieces** chosen by WFC edge labels (a wall end next to a wall end must get a pillar or a cap) | WFC rules (162) + 156 kit roles | P6 |
| Grid looks like a grid | **Dual grid** (modules on corners) and **irregular relaxed quads** with pieces deformed to fit (Stålberg) | KitPlacer | P6, option |
| Piece meets the ground | Pads written into the field before meshing; ground decals and a blend band in the shader (height-blend with the terrain material) | WorldRecipe order + shader | P5 |
| Overdraw and z-fight inside joints | **Merge per chunk** and drop faces two pieces hide from each other | KitPlacer bake | P6 (also saves draws) |

AUV-Net and COALESCE (section 9) are the ML versions of rows 2 and 4; the classic fixes above give the
same result for a fixed kit.

## 6. Performance budgets

Generate at start (or ahead while streaming); during play the world is fixed. *All estimates* until P1
measures them.

| Work | Budget on soucouyant | Notes |
|---|---|---|
| Land 1025² heightfield + 100k erosion drops | a few s at load (docs/TERRAIN.md: ~1 s per 100k drops on 257²) | runs once, cached in `.kkworld` |
| Field fill, one 32³ chunk (noise + CSG) | 0.1-0.3 ms per chunk per core (SIMD over 8 cells) | at load on all cores; GPU option 10-50× |
| MC, one 32³ chunk | 0.2-0.5 ms (skip all-empty/all-solid chunks: most are) | |
| DC, one 32³ chunk (QEF per active cell) | 0.6-1.5 ms | 3× MC |
| A 1 km × 1 km world with caves near the surface | ~5-15 s at load on 16 threads, then cached (second start: disk read) | about 15-40k non-empty chunks |
| Runtime voxel edit (dig) | main thread ≤ 0.2 ms (write the edit, queue); worker re-mesh ≤ 2 ms; visible in 1-2 frames | edits are integer ops, replay online |
| Clipmap terrain draw | ≤ 1 ms GPU for 8-10 levels of 255² | Losasso & Hoppe ran 60 fps on 2004 hardware |
| WFC (measured, cloud, 162) | dungeon 11×9 median 1.2 ms; town 8×8 0.18 ms; room clutter 0.14 ms | already fine at load |
| FEM patch awake | ≤ 4 ms physics budget, 10-30k tets on CPU | the FEMFX worlds research |
| Memory | field 2 B/cell raw, solid/empty chunks 0 B; 1 km² with 20 m of cave depth at 0.5 m ≈ 0.3-0.6 GB raw before compression | P1 measures with real recipes; budget 512 MB on PC, 128 MB phone |

Every technique is tunable (cell size, chunk size, mesher per material, LOD distances, edit budget,
FEM tets), shown in the demo panel and in the editor, per the "every effect tunable" rule.

## 7. Phases (for Kees to OK)

Order: the research now; building phases after 156 and 122c.

| Phase | What | Feeds |
|---|---|---|
| **P0** | This plan, `docs/PROCEDURAL_WORLDS.md`, lesson `world/each-technique-in-its-place` | — |
| **P1** | `VoxelField` + `Isosurface` (MC, greedy, surface nets) + `VoxelWorld` (chunks, worker re-mesh, Jolt mesh shapes). Tests: watertight, same seed same mesh, chunk borders match bit-for-bit, edits replay | **164 voxels demo** (one round: dig and build, block or smooth toggle, shared controls), W1. **Done in task 164** (docs/VOXELS.md): dual contouring landed here too; the runtime lives in `ScriptVoxels` rather than a separate VoxelWorld |
| **P2** | Transvoxel LOD; terrain holes (`Terrain::setHole` exists) + field samples the heightfield (one owner per spot); triplanar shared material table | caves under the hills. **Done**: Transvoxel LOD (`khy/VoxelLod.h`, docs/VOXELS.md "Far ground"); terrain holes (`holes = true`, `Terrain::cutArea`) and materials sharing the terrain's layers triplanar (`layer = "grass"`, voxel_ground.frag), docs/VOXELS.md "On the terrain" |
| **P3** | Dual contouring + QEF + octree simplification; "sharp" materials; CMS evaluated as an option | carved stone, blocks on smooth ground (W2) |
| **P4** | Geometry clipmaps for `Terrain` | big worlds, far land |
| **P5** | `WorldRecipe`: seed tree, regions, zones, stage order, worker runner, `.kkworld` cache, editor view of the stages | everything after |
| **P6** | `KitPlacer`: dual-grid WFC on the field (cavern walls, cliff kits), seam tools (world UVs, weld normals, trims, merge per chunk) applied to the city too | 156 look, Kees's seam gripe |
| **P7** | `Dungeon`: graph → rooms → carve → WFC dress; the dungeon demo moves onto it | dungeon demo, 133 |
| **P8** | `DeformZones`: VoxelEdit budget, crater from Hahn size, FEM patch from voxel cells (femfx P2), GPU field generation (option) | destruction in the land |
| **165** | One showcase demo, one scene per algorithm (below); scenes join as phases land | docs examples. **First push done in task 165** (`demos/worlds_demo`): 11 scenes, 37 small demos, one Lua file each; the clipmap, Transvoxel and KitPlacer demos wait for P2-P6 |

### Where it stands (19 Dec 2026) and the one-world scene

| Phase | State |
|---|---|
| P0 plan, P1 field + meshers, P2 Transvoxel + terrain holes + shared layers | done (docs/VOXELS.md) |
| P3 dual contouring | the mesher is done (P1, task 164); octree simplification and CMS are not |
| P4 clipmaps | not started; far land is streamed tiles (`terrain.stream`, khy/TerrainStream.h) |
| P5 `WorldRecipe` | not started as a brick: **`scene_12_one_world.lua` is P5 written by hand in Lua** (below) |
| P6 `KitPlacer` | not started (the kits scene places boxes) |
| P7 dungeon | partly: mission graph (khy/MissionGrammar.h), rules and themes (khy/DungeonRules.h, DungeonTheme.h); not yet carved into the voxel field |
| P8 deform zones | partly: voxel dig zones and breakables exist (scene 11); the zone flags, crater-from-size and FEM-from-voxels are not |

Since the plan, three more generators joined that a world is made of: **towns** (`house.generate`, khy/StreetPlan.h, G485:
streets and livable house-kit houses, saved as a layout file the editor edits), **our own trees and bushes**
(`terrain.treeKit`, `terrain.bushKit`, khy/TreeKit.h) and the **effects** a place has (`fx`, the 30 G887 additions).

**The one-world scene** (`demos/worlds_demo/scripts/scene_12_one_world.lua`, `KHY_OPTION_SCENE="one world"`) runs the stages
of section 3 in order on one land and logs each one's time ("one world: <stage> <ms> ms"):

1. **land**: `terrain.create` + `terrain.erode`. The heightfield is the truth for heights from here on.
2. **water**: `terrain.river` from the highest spring.
3. **paint**: `terrain.biomes` (rock on slopes, grass), then the flattest open spot is picked for the town.
4. **town**: `house.generate`; every lot and street is flattened and painted dirt *before* a house is placed, so the land
   the later stages read is the finished one; each kind of house is baked once (`house.plan{bake}`) and placed per lot.
5. **caves**: a voxel world in the hill (`ground = "terrain"`, `holes = true`): the terrain gives way over it and the cave
   walls wear the terrain's own grass and rock (one owner per spot, P2).
6. **plants**: trees and bushes scattered on the grass layer only (`layer = "grass", minWeight = 0.7`), so the town's
   dirt, the river bed and the rock stay clear without any extra masks. Painting is how stages hand space to each other.
7. **life**: a bonfire on the town's pad, fireflies in the wood, fog in the valley.

What the scene teaches for P5: the hand-over between stages is the terrain's layers and heights (paint and flatten),
not lists of exclusion boxes; the order is fixed (heights, water, paint, built things, carving, plants, life); and the
only stage that is slow at start is the house bake (one model per kind of house; cache it). **P5 next** is this
scene's order as a C++ stage runner (`khy/WorldRecipe.h`): the same seven stages as data, run on workers with a
per-stage cache (`.kkworld`), and an editor view that shows the land after each stage, so a level designer moves
a stage's settings and sees only that stage and the ones after it made again.

### 165: scenes and the small demos inside each

Each scene's code is the docs example for that brick (`docs/api/...` points at it).
What exists now (task 165, `demos/worlds_demo/README.md`): land, voxels, marching cubes, dual contouring,
far land (streamed tiles until P4), WFC tiled (2D, hex, 3D), WFC overlapping, dual-grid kits (boxes until
P6), dungeon (stage by stage), building grammar and city (modules as boxes; textured in the crowd demo),
deformable zones (rigid pieces; FEMFX patches with P8).

| Scene | Small demos inside |
|---|---|
| Voxels | blocks and greedy meshing; dig/build; field view (slice); chunk borders shown |
| Marching cubes | sphere/noise blobs; ambiguity cases 1-15 shown; Transvoxel LOD rings on/off |
| Dual contouring | cube vs MC side by side (sharp edges); QEF bias slider; octree collapse |
| Clipmap terrain | flying over 10 km; level colours; transition band on/off |
| WFC tiled | tile rules editable; backtracking watch; 2D, hex, 3D |
| WFC overlapping | learn from a sample picture; N size; output size |
| Dual-grid kits | paint solid corners, watch the kit dress itself (Bad North style) |
| Dungeon | graph → rooms → carve → dress, each step visible |
| Building grammar | lot → mass → floors → facade → floor plan → furniture |
| City | the 156 city, overview + walk |
| Whole world | all of the above in one recipe, generate at start, then walk, dig in a marked zone |

## 8. What we learn from each link Kees gave (non-ML)

- **mxgmn/WaveFunctionCollapse** (Gumin 2016, MIT): the two models (overlapping, simple tiled); entropy
  choice; we already reimplemented this (162).
- **marian42/wavefunctioncollapse** (MIT): infinite city of 3D blocks *with backtracking*, generated
  ahead around the player; module prototypes with connectors on each face. Takeaway: our streaming
  option for P5 (generate chunks ahead on workers) and per-face connector labels for KitPlacer.
- **uproomgames dev-log** (WFC): practical tile-socket labelling and weights; same lessons as 162.
- **CodingQuest2023/Algorithms**, **jdah gist** *(not loaded from the cloud)*: to read on the PC in a
  later phase.
- **JorisAR/GDVoxelPlayground** (MIT, Godot): brick-map ray marcher + cellular-automata materials.
  Takeaway: brick maps (8³ bricks, an occupancy bit per brick) skip empty space fast; cellular automata
  for sand/water in voxels is a later option (Noita/Teardown-like). Reference for 164.
- **Paul Bourke, Polygonising a scalar field**: the MC edge and triangle tables we write our own from.
- **GPU Gems 3 ch. 1** (Geiss 2007): density = `-y + noise octaves` with warp, terraces, pillars;
  MC on the GPU in passes (non-empty cells list, then vertices, then triangles); triplanar texturing;
  LOD as 3 chunk sizes. Takeaway: our field recipe and the GPU option.
- **metalisai/Aviz.Cms** + gist (CMS in C#): readable reference for Ho 2005 if we take CMS.
- **SebLague/Marching-Cubes**: compute-shader MC with a planet SDF; learning reference.
- **yycyyc/Smooth-Terrain-with-Blocks**: adaptive dual contouring where terrain and placed blocks meet,
  subdividing nodes at the meeting. Takeaway: exactly our "sharp blocks on smooth ground" case (P3, W2).
- **Lorensen & Cline 1987**: MC; known holes from ambiguous faces, fixed by a consistent face rule.
- **Ho et al. 2005 CMS**: MC's three problems (topology, cracks at adaptive borders, no sharp features)
  solved together by working on cube faces as 2D marching squares.
- **Ju et al. 2002 DC** + **Schaefer & Warren "secret sauce"**: Hermite data (crossing + normal) per edge,
  one vertex per cell at the QEF minimum; QR form for stable solves; mass-point bias for flat areas;
  octree collapse by QEF error = LOD.
- **Losasso & Hoppe 2004**: clipmap rings, toroidal updates, transition blending, zero-area stitch
  triangles; constant frame rate by throttling far levels.
- **Söderlund JCGT 2022**: ray tracing SDF grids directly (for the option row).
- **Müller 2006**, **Merrell 2010**, **Hendrikx 2013**: the building grammar and plans already in 156.
- **The three WFC videos** *(not watched, from the known talks)*: Stålberg (Bad North): dual grid,
  modules on corners picked by corner occupancy, irregular grid relaxed so it doesn't read as a grid.
  Bucklew (Caves of Qud): WFC as *one* tool inside a pipeline of other generators, overlapping model
  for room interiors, seeded from small samples. "Why I use WFC" (dev log): socket labels and weights.
  All three agree with the plan: the land/graph decides the shape, WFC decides the look.

## 9. ML papers: research notes only (no runtime ML)

| Paper | What it does | Classic idea we can take | Verdict |
|---|---|---|---|
| NMC, Neural Marching Cubes (Chen & Zhang 2021) | learns extra vertices inside MC cells to keep sharp features | sharp features need extra vertices per cell → DC/CMS do this classically | skip runtime |
| NDC, Neural Dual Contouring (Chen et al. 2022) | learns DC vertex positions, works on point clouds and unsigned fields | DC vertex placement is the key part; offline tool for scans later | skip runtime |
| IM-NET (Chen & Zhang 2019) | implicit field decoder (shape as a function) | a world is a field: same view as our VoxelField | skip |
| BSP-Net (Chen et al. 2020) | low-poly shapes as unions of convex cells from planes | convex decomposition for kit collision hulls (fracture "Later" row) | skip, idea noted |
| BAE-NET, DAE-Net | co-segmentation of shapes into parts | auto-labelling kit parts (window, door, trim) for seam rules | skip |
| DECOR-GAN, ShaDDR, DECOLLAGE, ART-DECO (Chen, Chen et al.) | add detail and texture to coarse voxels in a chosen style | **coarse voxels + a style from an example** = our dual-grid kit dressing with WFC from a sample | skip runtime, idea used in P6 |
| GenVDM (*from memory*) | vector displacement maps from one picture | VDM stamps as sculpt brushes for terrain/field (editor tool later) | skip |
| CAPRI-Net, SuperFrusta (Ganeshan et al.) | fit CSG primitives to shapes | CSG as the field's language: our recipe uses CSG ops | skip |
| COALESCE (Yin et al. 2020) | joins parts by *synthesizing the connection* between them | seams: the joint is its own piece → corner/trim pieces (section 5) | skip, idea used |
| LOGAN | unpaired shape transforms | — | skip |
| AUV-Net (Chen et al. 2022) | aligned UV maps so textures transfer across shapes | world-space/aligned UVs across kit pieces (section 5) | skip, idea used |
| Material Magic Wand (Jain et al.) | groups parts that should share a material | one material id across repeated parts | skip, idea noted |
| MobileNeRF (Chen et al. 2023) | bakes NeRF to textured polygons to raster on phones | rasterized polygons beat volumes on phones → keep meshing, not ray marching, by default | skip |
| tttLRM, BSD-GAN, theialab (*from memory / not loaded*) | large reconstruction model; image GAN; the SFU lab of Tagliasacchi | — | skip |
| GlobalMapper, COHO (He & Aliaga 2023, 2024) | learned city layouts of arbitrary block shapes | lots and buildings as a graph per block; check 156 handles non-rectangle blocks | skip runtime, idea for 156 |

## 10. Sources (cite in code as these phases land)

- Lorensen, W. E. and Cline, H. E. 1987. Marching Cubes. SIGGRAPH.
- Bourke, P. 1994. Polygonising a scalar field. paulbourke.net/geometry/polygonise/
- Ho, C.-C. et al. 2005. Cubical Marching Squares. Eurographics.
- Ju, T., Losasso, F., Schaefer, S., Warren, J. 2002. Dual Contouring of Hermite Data. SIGGRAPH.
- Schaefer, S. and Warren, J. Dual Contouring: "The Secret Sauce". Rice tech report.
- Lengyel, E. 2010. Voxel-Based Terrain for Real-Time Virtual Simulations (Transvoxel). PhD, UC Davis.
- Gibson, S. 1998. Constrained Elastic Surface Nets.
- Losasso, F. and Hoppe, H. 2004. Geometry Clipmaps. SIGGRAPH.
- Geiss, R. 2007. Generating Complex Procedural Terrains Using the GPU. GPU Gems 3, ch. 1.
- Söderlund, H. H. et al. 2022. Ray Tracing of Signed Distance Function Grids. JCGT 11(3).
- Gumin, M. 2016. WaveFunctionCollapse (MIT). Boris the Brave, DeBroglie (MIT). marian42 (MIT).
- Stålberg, O. 2018. Wave Function Collapse in Bad North. Everything Procedural Conference.
- Bucklew, B. 2019. Dungeon Generation via Wave Function Collapse (Caves of Qud).
- Dormans, J. 2010. Adventures in Level Design: Generating Missions and Spaces for Action Adventure Games.
- Müller, P. et al. 2006. Procedural Modeling of Buildings. Merrell, P. et al. 2010. Computer-Generated
  Residential Building Layouts. Hendrikx, M. et al. 2013. Procedural Content Generation for Games: A Survey.
- He, L. and Aliaga, D. 2023 GlobalMapper; 2024 COHO.
- Müller, M. et al. 2013. Real Time Dynamic Fracture with Volumetric Approximate Convex Decompositions.
  Hahn, D. and Wojtan, C. 2016. Fast Approximations for Boundary Element Based Brittle Fracture Simulation.
- AMD FEMFX (MIT). JorisAR/GDVoxelPlayground (MIT). yycyyc/Smooth-Terrain-with-Blocks. metalisai/Aviz.Cms.
  SebLague/Marching-Cubes. ML papers as listed in section 9.

## Lesson

`docs/lessons/world/each-technique-in-its-place.md`.
