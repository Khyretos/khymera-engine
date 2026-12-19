# SCENES.md — levels built from asset packs

`assets/scenes/*.scene.json` are levels made of Synty pack assets. The files name
assets and never contain them: the packs are paid, so they stay in the
git-ignored `assets/synty/` (one folder or symlink per pack) and are found
by file name through `AssetCatalog`. Anyone with the same packs gets the
same scene.

- Format and placement rules: `engine/include/khy/SceneFile.h`.
- Loading (render + collision): `engine/include/khy/SceneLoader.h`.
- In `khy_demo`: the **Scenes** panel has a Go button per scene and "Back to
  the course". `KHY_SCENE=town_block ./games/khy_demo` starts in one.
  `KHY_DEMO_AUTOPILOT=1` sprints from the spawn toward -Z and vaults or
  climbs whatever is in the way.
- Building one: the sandbox (`games/sandbox`, HISTORY.md "Sandbox") saves
  khy.scene files, by default `scenes/sandbox.scene.json`, with spawn,
  sun, ambient, point lights, per-object collision, texture variants and
  breakable materials. `SceneFile::save()` writes the same format back
  (short floats, one line per vector, defaults left out), so saving a
  loaded scene changes nothing (`SceneFile.SavesAndLoadsBackTheSameScene`).
- Tests: `SceneTrails.*` in `tests/test_locomotion.cpp` run both trails
  headless, and the town block again after a save round trip. They skip
  when the packs are missing (CI).

## A game's own models and scenes

A game folder (`games/<game>/`, made by `tools/new_game`) can hold its own
`models/` and `assets/scenes/` folders next to `scripts/`:

- `models/`: `.glb`, `.gltf`, `.fbx` or `.obj` files, in any subfolders.
  They join the asset catalog as the pack `game`, searched before the
  installed packs, so `models.load("Fox")` and a scene object with
  `"asset": "Fox"` find `models/Fox.glb`. They load with their animation
  clips, and no pack atlas is guessed for them.
- `assets/scenes/`: `*.scene.json` files. `scene.list()` and `scene.load(name)`
  look here first, then in the shared `assets/scenes/` folder.

Both are copied to the runtime folder (`bin/runtime/`) with the scripts (the template's
CMakeLists.txt), so a shipped game finds them too. While you develop they
are read from the game's source folder.

### Building a game's level

The sandbox's Build mode is the level editor for any game. Give it the
game's folder, and optionally a level name (default `level`):

    ./build/bin/games/sandbox games/my_game          # games/my_game/scenes/level.scene.json
    ./build/bin/games/sandbox games/my_game arena    # games/my_game/scenes/arena.scene.json

It opens in Build mode with the game's own `models/` in the Assets
panel (next to any installed packs) and loads the level if it exists.
Place, move, rotate and scale with the gizmo, set the spawn point, mood
and lights, then Save (Ctrl+S): the level is written to the game's
`assets/scenes/` (the folder is made if needed), and the game loads it with
`scene.load("arena")`. See [games/sandbox/README.md](../games/sandbox/README.md)
"Build mode" for the controls.

## Scenes made in the editor

A game can have many scenes, each one a level of its own, and switch
between them while it runs (like Unity's scenes or Godot's scene files).

- **File > New Scene...** starts an empty one. **File > Save Scene As...**
  saves what is placed now under a name. Both write
  `scenes/<name>.scene.json` in the game's folder, in the same format as
  every scene on this page.
- **File > Open Scene** opens another. When the open one has unsaved
  changes, the editor asks *Save changes to <scene>?* with **Save**,
  **Don't Save** and **Cancel**. The open scene's name is in the menu
  bar and the window's title, with a `*` while it has unsaved changes.
- **Save** (Ctrl+S) writes the open scene with everything else.
- **File > Start the Game Here** writes `"startScene": "<name>"` in
  `game.json`. The first scene a game gets is its start scene until you
  pick another.
- In Lua, `scene.switch("level_2")` goes to another scene between this
  frame and the next. The player moves to the scene's spawn point, and
  hook `SceneChanged (name, spawn, yaw)` runs. `scene.current()` says
  which scene is open. The node editor has **Switch scene**, **Which
  scene** and **When a scene opens**.

What is in a scene: the things placed in the editor (models, prefabs),
where they stand, their names, groups, tint and whether they are hidden,
plus the scene's spawn point, lights, mood and graphs. What scripts place
is not in a scene. The scripts run in every scene, and the editor's
changes to what they place stay in `scripts/editor_placed.json`.

### Moving a script's level into the scene

A level a script builds (roads, pavements, trees, ground tiles) can become
the scene's own, so you can delete, move and swap every piece of it.

- **File > Move Script Content into Scene** lists the scripts that placed
  models, static boxes or lights, with how many. Pick one, such as `town1.lua`.
- In the Scene tree, right-click a script's model, a static body, a light,
  a group of models or several picked things: **Move into Scene**.
- From Lua: `editor.moveIntoScene("town1.lua")`.

The editor places its own copy of each one. Models keep their asset,
place, tint, texture, paint, material colours (`models.color`), name and
group. A static box becomes a copy of the `scene_box` prefab
(`prefabs/scene_box.prefab.json`, a white 1 m cube with a collider), sized
by its scale and coloured by its tint. A box with another friction or bounce
gets a prefab of its own (`scene_box_f20_b10`: friction 0.2, bounce 0.1), so
an icy ramp stays icy. An invisible wall stays a hidden copy that still
collides. A light (`light.point`) becomes a copy of a light prefab
(`scene_light_ffb36b_i300_r80_sq`: colour, strength in hundredths, reach in
tenths of a metre, `_sq` for inverse-square falloff, `_sh` for shadows), one
prefab per look. The script's own models and boxes
are kept unseen and without a collider, so the script still has its ids and
works as before. They are found again on every run by their script, model
file and the place the script put them, to the centimetre, so a script
that spawns more or fewer things first still finds the same ones.
`editor_placed.json` keeps them in `bakedModels`, `bakedLights` and
`removedBodies`. A script's light that was moved in keeps its slot, so the
script's handle still works, but it stays off, even when the script calls
`light.set{on = true}`.

Some things stay with the script that made them, and the status bar says
how many and why:
- anything the script moves, shows, hides, animates, holds or nests after
  making it, and lights it moves or changes (`light.move`, `light.set`)
  before you move them in. A street lamp a day-night script switches on at
  night only counts as changed once the script has switched it: move a
  town's lights in at night, or leave the lamps with the script;
- lights that are switched off;
- tilted boxes, glass, spheres, capsules and wedges;
- boxes on a collision layer of their own;
- generator pieces, prefab copies and the game's C++ models.

It is one undo step. **Save** keeps it in the open scene, or in
`editor_placed.json` when no scene is open (**Save Scene As** then gives
it a scene file). Scene files keep each copy's own look as `"colors"`
(`{"0": [r, g, b]}`, by material number) and `"paint"`.

The script's own things are kept, unseen, rather than skipped. A script
holds the ids `models.spawn` and `light.point` gave it, and the editor's
other edits to that script's models are found by spawn order
(`"town1.lua#12"`). A script that left them out would shift every later
key, so edits would land on the wrong model.

### Breakables into the scene

Pick a breakable's row (a house, a shed, furniture) and **Move into Scene**
(or File > Move Script Content into Scene for everything a script made): it
is written as it lies now into `scenes/parts/<its key>.json` (the baked-wreck
format, khy/BreakableBake.h) and put back from that file at every start; the
script's original is deleted by its key. `editor_placed.json` keeps the list
(`sceneWrecks`). The scene's breakable hides, moves and deletes like any other.
Ctrl+Z takes the scene's copy away and brings the original back. A game that
follows its houses by the ids its script got (KD's jobs and medals) listens
to `hook.Add("BreakableHandover", ...)`: it runs with `{original id}`, the
copy's ids and the original's key whenever the copy is put back (Move into
Scene, every start), and the other way round on Ctrl+Z, so the game swaps the
ids it keeps. `sceneWrecks` maps each file to that original's key.

### A town's houses: View > Town layout

A town's houses are level
data already: a layout file (`levels/<name>.layout.json`, read by
`house.layout`) lists each one as a lot with its building (`row`, `semi`,
`villa`), homes, seed, place (`pos`, the front wall's corner, `[x, z]`) and
turn (`yaw`), and the game builds every house from it with its own rules
(KD: breakable pieces, gardens, medals, sleeping houses). The **Town
layout** panel edits that file:

- pick a lot in its list, or click its ground in the scene view (drawn as
  an outline at the town's `"origin"`, `[x, y, z]`, 0 when the file has none);
- move and turn it with the scene's gizmo (one undo step per drag), or type
  its place and turn;
- change its building, homes or seed (**New seed** gives another house of
  the same kind), **Copy** it or **Delete** it, or **Add** a new lot;
- **Save** writes the file (the game's own keys stay), **Save and rebuild**
  also runs the game's scripts again, so the level restarts with every house
  built from the file. A snapshot of the old file is kept (History).

Levels that scripts build from a level file (the Level panel's
`levels/<name>.level.json`, or a game's own layout file) are listed in
`game.json` `"levels"`, so the editor's scene list can name them:

```json
"levels": [
  { "name": "site", "label": "Job site", "file": "levels/site.level.json",
    "builtBy": ["game.lua"], "option": "level=site" }
]
```

`label` is what the list shows (the name when there is none). `builtBy`
names the scripts that build the level, as one name or a list. `option`
is the `KHY_OPTION_<NAME>=value` a run sets to start there; leave it out
when there is none. An entry without a `name` or a `file` is skipped.
`KHY_OPTION_MANIFEST_LEVELS=off` reads no list.

## Getting the packs

`tools/fetch_assets.sh` downloads packs from the asset share and extracts
them into `assets/synty/` (`--list` shows what's there; one zip at a time,
deleted after extracting; `.unitypackage` files are unpacked to their real
paths). Example: `tools/fetch_assets.sh POLYGON_Town ANIMATION_`.
It needs `KHY_SHARE_HASH` (the share's private link hash, never committed).

The startup intro (khy::LogoIntro) uses no packs: its logo is built from
`assets/branding/kreative-kompas-logo.svg`, which is Kreative Kompas's own
and committed.

## Reproducing a scene

1. Put the pack in `assets/synty/` (or `KHY_ASSETS_DIR`) under any name:
   `PolygonTown_Source_Files`, `POLYGON_Town_SourceFiles_v5` and a name
   of your own all work (docs/ASSETS.md).
2. Run `khy_demo` and pick the scene. Missing assets are logged by name and
   the rest still loads.

## Town block (`town_block.scene.json`)

Pack: **POLYGON Town** (`PolygonTown_Source_Files`). 154 instances of 29
assets. A street with a road and a speed bump, three houses and a shop on
the north side, a house and deck on the south side, a picket fence with a
gate, hedges, a wooden back fence, boxes, barrels, a cart, lamps and trees.
Spawn faces the picket fence, which is a vault.

SM_Bld_House_Deck_01, SM_Bld_House_Deck_Rail_01, SM_Bld_House_Preset_02,
SM_Bld_House_Preset_03, SM_Bld_House_Preset_05, SM_Bld_Shop_01,
SM_Bld_Shop_Concrete_01, SM_Env_Fence_White_Gate_01,
SM_Env_Fence_White_Straight_01 ×8, SM_Env_Fence_Wood_Straight_01 ×20,
SM_Env_Grass_01 ×80, SM_Env_Grass_Patch_04, SM_Env_Hedge_01,
SM_Env_Hedge_03, SM_Env_Path_01 ×10, SM_Env_Road_01 ×10,
SM_Env_Road_SpeedBump_01, SM_Env_Tree_01, SM_Env_Tree_02, SM_Env_Tree_03,
SM_Env_Tree_Pine_01, SM_Env_Tree_Tall_01, SM_Env_Tree_Tall_02,
SM_Prop_Barrel_01 ×2, SM_Prop_CardboardBox_01, SM_Prop_CardboardBox_02,
SM_Prop_CardboardBox_03, SM_Prop_Cart_01, SM_Prop_LampStanding_01 ×2

## Forest trail (`forest_trail.scene.json`)

Pack: **POLYGON Nature** (`POLYGON_Nature_Source_Files`). 57 instances of
37 assets. A trail along -Z from a camp: a log to step over, a broken
pillar, a stone wall, a stump and a fence to vault, a rock shelf to climb,
then a curved bridge, ruins and rocks too big to get over. Trees and plants
line it; two mountains close the view.

SM_Plant_Bush_01 ×2, SM_Plant_Bush_03 ×2, SM_Plant_Fern_01,
SM_Plant_Fern_02 ×2, SM_Plant_Flowers_01, SM_Plant_Mushrooms_01,
SM_Prop_Bridge_Curved_01, SM_Prop_CampFire_01, SM_Prop_Chest_Wood_01,
SM_Prop_Fence_01 ×3, SM_Prop_Pillar_Arch_Moss_01, SM_Prop_Pillar_Broken_01,
SM_Prop_Pillar_Broken_Moss_02, SM_Prop_Pillar_Moss_01, SM_Prop_StoneWall_01,
SM_Prop_TorchStick_01 ×2, SM_Rock_Boulder_01, SM_Rock_Cluster_Large_02,
SM_Rock_Pile_04, SM_Rock_Rounded_01, SM_Rock_Small_01, SM_Rock_Tile_03,
SM_Rock_Wall_01, SM_Terrain_Ground_Mound_Large_01 ×2,
SM_Terrain_Mountain_01, SM_Terrain_Mountain_02,
SM_Terrain_Rubble_Pebbles_01 ×6, SM_Tree_Birch_01 ×2, SM_Tree_Birch_02 ×2,
SM_Tree_Birch_03 ×2, SM_Tree_Log_01, SM_Tree_Pine_01 ×2, SM_Tree_Pine_02 ×2,
SM_Tree_Pine_Small_01 ×2, SM_Tree_PolyPine_01 ×2, SM_Tree_Round_02 ×2,
SM_Tree_Stump_01

## Showcase course art (`games/showcase/course_art.scene.json`)

Packs: **POLYGON Nature** and **POLYGON Town**. 108 instances of 37 assets,
placed on `khy_demo`'s course itself (not a separate level), around the
stations: a rock heap, dead trees, ash and torches at the lava; reeds, a
bench, deckchairs, a lamp and a tree at the pool; barrels, boxes, a cart
and a shed at the breaking yard; hedges along the north wall; pines behind
the trick wall; pines and mountains beyond the walls, houses, a shop and a
church to the south and east. It loads only when every asset is installed
(otherwise the course stays plain boxes); `KHY_COURSE_ART=0` leaves it out.

POLYGON Nature: SM_Plant_Bush_01 ×2, SM_Plant_Fern_01 ×4,
SM_Plant_Flowers_01 ×6, SM_Plant_Grass_03 ×15, SM_Plant_Reeds_01 ×2,
SM_Plant_Reeds_02, SM_Prop_TorchStick_01 ×2, SM_Rock_Pile_01,
SM_Rock_Pile_Curved_01, SM_Rock_Small_01 ×2, SM_Terrain_DustPile_Long_01,
SM_Terrain_DustPile_Small_01, SM_Terrain_Mountain_01,
SM_Terrain_Mountain_02, SM_Terrain_Mountain_03, SM_Tree_Birch_01 ×2,
SM_Tree_Dead_01, SM_Tree_Dead_02, SM_Tree_Pine_01 ×3,
SM_Tree_Pine_Large_01 ×16, SM_Tree_PolyPine_01 ×18, SM_Tree_Round_01

POLYGON Town: SM_Bld_Church_01, SM_Bld_GardenShed_01,
SM_Bld_House_Preset_01, SM_Bld_House_Preset_04, SM_Bld_Shop_02,
SM_Env_Hedge_01 ×7, SM_Env_Tree_Tall_01 ×2, SM_Prop_Barrel_01 ×2,
SM_Prop_CardboardBox_01, SM_Prop_CardboardBox_03, SM_Prop_Cart_01,
SM_Prop_Deckchair_01 ×2, SM_Prop_ParkBench_01, SM_Prop_Pool_Float_Ring_01,
SM_Prop_Streetlamp_01 ×2

Two assets looked wrong on the engine's loader and were swapped out:
SM_Plant_FlowerPatch_01 (flat squares of the atlas) and
SM_Tree_Willow_Medium_01 (untextured, grey leaves).

## Farm demo

Its level is `assets/scenes/farm.scene.json`.

Used by `demos/farm_demo` (the dog on a farm, AI core). The level was
generated by a script and is 60 objects from **POLYGON Farm** on a
170 × 170 m ground, with the spawn at (0, 0, 8) facing -Z.

- Buildings: `SM_Bld_Barn_01`, `SM_Bld_Silo_01`, `SM_Bld_Farmhouse_01`.
- Props: `SM_Prop_Windmill_01`, `SM_Prop_Well_01`, `SM_Veh_Tractor_01`,
  `SM_Prop_Trough_01` ×3, `SM_Prop_Hay_Pile_01`,
  `SM_Prop_Hay_Bale_Round_01` ×4, `SM_Prop_Hay_Bale_Square_01` ×2.
- Fences: `SM_Prop_Fence_Wood_01` ×6 (sheep meadow),
  `SM_Prop_Fence_Wood_Round_01` ×5 (pig pen), `SM_Prop_Fence_Wire_01` ×5
  (cow pasture).
- Trees: `SM_Env_Tree_Apple_Grown_01` ×2, `SM_Env_Tree_Pear_Grown_01`,
  `SM_Env_Tree_Large_01`, `SM_Generic_Tree_01`..`04` (×3 each),
  `SM_Generic_Tree_Patch_01`/`02` (×2 each).
- Horizon: `SM_Generic_Mountains_Grass_01` ×8, scaled (2, 1.5, 2).
- Animals, loaded in code rather than from the scene file:
  - **POLYGON Dogs** `Unity_SK_Animals_Dog_01`, keeping only the
    `GermanShepherd_*` or `Fox_*` material parts. Clips from
    `FBX/Animations`: Locomotion Standing/Walking/Running;
    Actions_Standing Eat/Drink/Sniff/Bark/TailWag; Attack Bite;
    Sleep Idle.
  - **Farm Animals Animated by Quaternius** (CC0): `Sheep` (scale 0.23),
    `Cow` (0.3), `Pig` (0.2) and `Horse` (0.28), with their own clips.
    Sheep and pigs only have Idle and Jump, so they hop.

## Things the packs taught the engine

- **Same names, different packs.** POLYGON City and POLYGON Town both
  have SM_Bld_Shop_01, SM_Env_Road_01, SM_Env_Grass_01 and more, as
  different models. A scene's `"packs"` list now decides which one loads
  (`AssetCatalog::find(name, packs)`); before that, the town was quietly
  built from some City models.
- **Mixed units.** Some City FBX files say centimeters but hold meters and
  load 100x too small. `loadModel` scales an unskinned model from a
  centimeter file up 100x when it comes out under 10 cm on every axis
  (`ModelLoadOptions::fixUnitMismatch`).
- **Textures the FBX doesn't name.** Synty meshes are UV-mapped onto the
  pack atlas even where the material names no texture (Town roofs,
  fences), so those get the atlas, unless the material has a deliberate
  colour (blue glass). A few meshes use their own image instead: the road
  points at an artist's missing .psd but is meant for
  `PolygonTown_Road_01.png`, and Nature trees' "Trunk"/"Leave" materials
  are meant for `Birch_Trunk_Texture.png` and `Leaves_Pine_Texture.png` /
  `Leaves_Generic_Texture.png`. `AssetCatalog::namedTexture` finds these
  by the asset's and the material's names. Leaves are cutout cards, so
  the model shader now discards transparent texels.
- **NatureBiomes foliage.** Those FBX files hold placeholder materials
  ("lambert2058", no texture) and every level of detail at once
  (`_LOD0`..`_LOD3`, the last a flat card). The loader keeps the finest
  level of each part (`ModelLoadOptions::finestAuthoredLod`; the engine
  makes its own coarser ones), and the pack's `MaterialList_*.txt`
  (`khy/MaterialList.h`) names each part's images: `Branches_01.tga` for
  branches, `leafPatch_04.tga` for leaves. A tree's leaves and trunk are one
  mesh drawn with two images; vertex colour blue tells them apart (1 =
  leaves, 0 = trunk), so `splitFoliage` makes them two parts. Synty's
  foliage shader draws cards with culling off; the loader gives leaf and
  branch cards their backs instead (`makeTwoSided`), so they show from
  both sides. Their materials have `alphaTest` on, so the shadow pass
  draws them with `shadow_cutout*.vert/frag` and the crowns cast
  leaf-shaped shadows, not the solid outline of their cards. (A game must
  list those three shaders with the others; without them the leaves cast
  solid shadows and the log says so.)
- **Parts with several images (task 224).** A part the MaterialList draws
  with two images is split by material in the file, in an order the list
  doesn't give. A material with its own texture keeps it. The one material
  the file left untextured gets the list's one image that isn't the pack
  atlas: the wire fence's `lambert2` gets `Fence_Alpha.tga`, drawn from
  both sides with its holes (a name with "alpha" or "cutout" in it).
  Untextured glass (a vehicle's "Glass") is drawn dark blue-grey and
  smooth instead of taking the atlas, and a skinned vehicle (`SK_Veh_*`)
  uses its static name's (`SM_Veh_*`) list entry.
- **Open and flipped meshes.** Ray casts hit back faces too, like the
  character does, so the probe can't see through a wall the capsule
  can't pass.
- **Seams.** A fence is a row of panels. The probe casts from both
  shoulders as well as the middle, because a centre ray slips through the
  gap between two panels.
- **Uneven tops.** Rocks have bevelled rims and lumpy tops. The probe
  looks a second time further in when the rim is sloped, and a climb
  stands on the ground under the target spot, lifted a little if the
  ground rises under the capsule's rim.
- **Sheets, not solids.** `SM_Terrain_RiverSide_01` is a surface whose
  near edge hangs at head height with nothing below it, so it can't be
  climbed; the trail uses `SM_Rock_Tile_03` instead.

## Jiggle demo, body scene (`demos/jiggle_demo`)

Not a scene file: the demo loads one body by name and gives it
soft-tissue bones in code (`khy::addHumanoidSoftTissue`: two breast and two
glute bones, belly and thigh skin zones).

- Body: `assets/bodies/vitruvian_voluptuous.glb`, in the repository (CC0:
  CharMorph's Vitruvian body shaped to a full figure by
  `tools/vitruvian/build_body.py`, licence note in `assets/bodies/`), a
  mesh with one skin texture and Vitruvian's own skeleton and skin weights
  (Mixamo's 52 bones; the clips reach it by bone name), no reshaping.
  `KHY_JIGGLE_BODY` picks another file (one with no skeleton is auto-rigged
  at load, `khy::autoRigHumanoid`).
- Or a Synty character (reshaped: bust +7.5 cm, glutes +6 cm, hips +3 cm), only
  when `KHY_JIGGLE_CHARACTER` names one (`SK_Character_Female_Gypsy`,
  `SK_Character_Female_Peasant_01`, `SK_Character_HipsterGirl`...) and the
  pack is in `assets/synty/`. Texture: the pack's own atlas via `packLoadOptions`.
- Clips: Quaternius Universal Animation Library,
  `assets/animations/UAL1_Standard.fbx` (Idle_Loop, Walk_Loop,
  Jog_Fwd_Loop, Sprint_Loop, Jump_Start, Jump_Loop, Jump_Land), retargeted.
- The jelly scene uses no assets.

Put the pack in `assets/synty/POLYGON_Fantasy_Characters/` (a symlink to
the shared cache works) or set `KHY_ASSETS_DIR`.

## Duel (`games/duel`)

No Synty packs. Fighters: Quaternius Universal Animation Library (CC0), the
mannequin and clips from `assets/animations/UAL1_Standard.fbx` (Idle_Loop,
Walk_Loop, Punch_Jab, Punch_Cross, Hit_Chest, Hit_Head, Jump_Start,
KipUp, Crouch_Idle_Loop, Dance_Loop, Yes: `Body.cpp` takes the first clip
of each list that exists, so most of these are fallbacks for when UAL 2
is missing)
and, when present, UAL 2's melee clips (`UAL2.fbx`: Melee_Hook,
Melee_Uppercut, Melee_Knee, Hit_Knockback, LayToIdle, Walk_Fwd/Bwd/L/R_Loop)
from `assets/animations/` or `KHY_ASSETS_DIR/Universal Animation Library 2/Unity/`.
The ring, gym and benches are boxes built in code.

## Goblin Horde (`games/goblin_horde`)

Not a scene file: the fort, trees and rubble are boxes built in code.
Every model is named in [data/foes.yml](../games/goblin_horde/data/foes.yml)
and [data/heroes.yml](../games/goblin_horde/data/heroes.yml); the first
one found is the fallback, then the UAL mannequin.

- Goblins: **POLYGON Goblin War Camp** (every goblin is a part of
  `FBX/Characters/Characters.fbx`, e.g. `SM_Chr_Warrior_Male_01`,
  `SM_Chr_Archer_Female_01`, `SM_Chr_Shaman_01`) and **POLYGON Dungeon
  Pack** (`Character_Goblin_*`, `Character_Goblin_WarChief`). Their
  weapons, bows, staffs and hats come from both packs.
- Bosses: **POLYGON Fantasy Rivals** `SK_BR_Character_Troll_01`,
  `_Big_Ork_01`, `_BarbarianGiant_01`, `_Pig_Butcher_01`.
- Heroes: **POLYGON Fantasy Characters** (king, queen, rogue, druid, bard,
  witch, sorcerer, peasant) and the Dungeon Pack knights.
- Clips: Quaternius UAL 1 (the full `UAL1.fbx` from the pack, added to the
  43-clip `UAL1_Standard.fbx` the repository ships) and UAL 2
  (`Sword_Regular_A/B/C`, `Sword_Heavy_*`, `Melee_Knee`, ...), retargeted
  by bone name. The War Camp goblins use Synty's older bone names
  (`Shoulder_L`, `Elbow_L`, `UpperLeg_L`); `khy::canonicalBoneName` pairs
  them with UAL's.

## Pet Companion (`games/pet_companion`)

Not a scene file: the garden is placed in code, and built from blocks when
the packs are missing.

- **POLYGON Town**: `SM_Env_Fence_Wood_Straight_01`, `SM_Prop_Doghouse_01`,
  `SM_Env_Tree_01`, `SM_Env_Tree_02`, `SM_Env_Hedge_01`, `SM_Prop_Barrel_01`,
  `SM_Env_Grass_01`, `SM_Item_Ball_Soccer_01`.
- The dog: **Quaternius Farm Animals** (CC0), `Pug`.
- The player: the UAL mannequin (`assets/animations/UAL1_Standard.fbx`).

## Platoon (`games/platoon`)

Not a scene file: the training ground is placed in code, and the cover is
built from blocks when the pack is missing.

- **POLYGON Prototype**: `SM_Prop_Crate_01`, `SM_Prop_Crate_02`,
  `SM_Prop_Crate_03`, `SM_Prop_Barrier_01`.
- Soldiers on both sides: the UAL mannequin
  (`assets/animations/UAL1_Standard.fbx`).

## Party (`games/party`)

Not a scene: the packs only give the start menu's Body row its people;
without them everyone is a bean.

- **POLYGON City Characters**: `SK_Character_Jock`,
  `SK_Character_Tourist`, `SK_Character_FireFighter`,
  `SK_Character_Paramedic`, `SK_Character_Grandpa`,
  `SK_Character_Grandma`, `SK_Character_HipsterGirl`,
  `SK_Character_PunkGuy`, `SK_Character_SummerGirl`,
  `SK_Character_Roadworker`, `SK_Character_Hotdog`.
- Their animation: the UAL mannequin's clips
  (`assets/animations/UAL1_Standard.fbx`), retargeted.

## Flying (`demos/flying_demo`)

Not a scene file: the island, trees, hangar, tower, office towers, rings,
smoke and explosions are built in code from the island's seed.

- The planes: **POLYGON Stunt Plane**, `SM_Veh_Plane_Stunt_01`
  (`SourceFiles/FBX/`), split by mesh name into the body, `_Prop`,
  `_Flap_fl_01/_02`, `_Flap_fr_01/_02`, `_Flap_rl_01`, `_Flap_rr_01`,
  `_Flap_Tail`, `_Cockpit_Stick`, `_Glass` and `_Wheels`
  (`_Crop_Duster` is left out). Paint jobs: `Polygon_Plane_Texture_01`
  to `_04`. Without the pack the planes are built from boxes.
- Dogfight's houses (optional): **POLYGON Town**,
  `SM_Bld_House_Preset_01` to `_11`, `SM_Bld_Shop_01` to `_03` and
  `SM_Bld_Church_01`, loaded the first time a dogfight starts. Without
  the pack the houses are boxes.
- The Canyon and Mega City maps use no art packs: the plateau, the gorge,
  its rock pillars and bridges, the city's towers, parks and sky bridges
  are all built in code from the map's seed.

## Racing (`games/racing`)

Not a scene file: the tracks are built in code from `games/racing/tracks/`
and the props placed along them, well clear of the road.

- The cars: **POLYGON Street Racer**, `SK_Veh_Preset_Muscle_01` to `_04`,
  `SK_Veh_Preset_Sports_01` to `_04`, `SK_Veh_Preset_Exotic_01` to `_04`,
  `SK_Veh_Preset_Sedan_01` to `_04`, `SK_Veh_Preset_Hatch_01` to `_04`,
  `SK_Veh_Preset_Ute_01` to `_04` (`SourceFiles/FBX/Veh/`), split into the
  body and the wheels by mesh name. Paint jobs: `PolygonStreetRacer_Veh_Tex_*`
  (`Textures/Vehicles/`), carbon parts `PolygonStreetRacer_Texture_Carbon`.
- Trackside: `SM_Prop_Pole_Large_Lights_01`, `_02`, `SM_Prop_Sign_Start_01`,
  `SM_Prop_Sign_Finish_01`, `SM_Prop_Barrier_Tyre_StackA_01`, `SM_Prop_Barrier_Tyre_StackA_02`,
  `SM_Prop_Barrier_Tyre_StackB_01`, `SM_Prop_TyreStack_01`,
  `SM_Prop_ToolCabinet_01_Preset`, `SM_Bld_RepairShop_Large_01` (the oval's
  pit garage), `SM_Bld_Warehouse_01`, `SM_Bld_Crane_01`,
  `SM_Prop_Container_Stack_01`, `_04`, `_07`, `SM_Prop_Container_Large_Stack_02`
  (the docks), `SM_Env_Dirt_Pile_01` to `_03`,
  `SM_Bld_Shelter_01` (the derby's scrapyard).
- The rally stage: **POLYGON Nature**, `SM_Tree_Pine_01`, `SM_Tree_01`,
  `_02`, `_03`, `SM_Tree_Birch_01`, `SM_Rock_01` to `_03`, `SM_Rock_Small_01`.
- Without the pack every car is a coloured block of its type's size and
  the tracks have no props; the log (info) and the start menu say so.

## Demos that use no packs

These run the same with or without any asset pack: `climb_race`, `tennis`,
`procedural_demo`, `physics_demo`, `melt_demo`, `sea_demo`, `audio_demo`,
`starter_game` and `cookbook`.
`khy_demo` dresses its course with the art listed under "Showcase course
art" above when the packs are there, and plays the same without them.

## Streaming a big world

A world that does not fit in memory is cut into cells; the ones near the player load,
the ones far away unload, and the game never stops to load a level. That is Unreal's
World Partition and level streaming, or Unity's additive scenes. `khy::WorldStreamer`
(`khy/WorldStream.h`, ENG-F64 and ENG-F78) decides what to load and unload; the game
does the work, so a cell can be a scene file, objects spawned from a table, terrain
built on the spot, anything, in the background or at once.

| Rule | |
|---|---|
| **Load** | a cell loads when a *focus* (the player, the camera, a second player) comes within its `loadRadius` of the cell's edge |
| **Unload** | only when *every* focus is beyond its `unloadRadius` (at least the load radius). The gap between them is the hysteresis: standing on a border does not load and unload every frame |
| **Order and budget** | `maxLoaded` caps the cells loaded or loading at once (0: no limit; the nearest load first, the rest wait; forced and persistent cells ignore it); nearest first (a cell's `bias` takes metres off its distance: a cell that matters more); at most `maxStarts` loads begun per frame and `maxLoading` in flight; unloads farthest first |
| **Failure** | a load that fails, or takes longer than `loadTimeout`, is retried after `retryDelay`, up to `maxRetries` times, then given up on (and not waited for by `ready()`) |
| **Loading screens** | cells within `requiredRadius` of a focus are the ones to wait for: `progress()` is 0 to 1, `ready()` is true when they are all in |
| **Data layers** | a cell can be in a named `layer` (`cells = {{layer = "props"}}` or `grid = {layer = ...}`); `world.layer(name, false)` keeps every cell of it unloaded, whatever the distance, pin or force, until it is on again |
| **Always there** | `persistent` cells load first and never unload; `pin` keeps a cell once it is in; `force` loads a cell from anywhere |

```lua
world.stream{
  grid = { prefix = "tile", size = 128, x = { -8, 8 }, z = { -8, 8 } },       -- or cells = { { name, min = {x, z}, max = {x, z} }, ... }
  loadRadius = 200, unloadRadius = 260, requiredRadius = 100,
  followCamera = true,                                                      -- or world.focus("player", pos) every frame
  load = function(cell)                                                     -- cell.name, cell.data, cell.minX .. cell.maxZ, cell.x, cell.z (the middle)
    -- read and parsed on a worker thread while the game runs (scene.load would stop the frame)
    loads[cell.name] = scene.loadAsync(cell.name, Vec(cell.x, 0, cell.z), function(s, why)
      loads[cell.name] = nil
      if not s then world.failed(cell.name, why) return end
      tiles[cell.name] = s
      world.done(cell.name)
    end)
    if not loads[cell.name] then return false, "no such tile" end
    return "pending"                                                        -- in when world.done is called
  end,
  unload = function(cell)
    if loads[cell.name] then scene.cancel(loads[cell.name]) loads[cell.name] = nil end   -- left before it was in
    if tiles[cell.name] then scene.unload(tiles[cell.name]) tiles[cell.name] = nil end
  end,
}

hook.Add("CellLoaded", "streaming", function(e) print("in:", e.name) end)      -- CellUnloaded, CellFailed (e.reason)
hook.Add("Think", "loading", function() showBar(world.progress()) if world.ready() then startGame() end end)   -- a loading screen
```

`world.state(name)` is `"unloaded"`, `"loading"`, `"loaded"` or `"failed"`; `world.loaded()` and
`world.loading()` list cells; `world.distance(name)`, `world.pin(name [, on])`,
`world.force(name [, on])`, `world.layer(name [, on])`, `world.unfocus(id)`, `world.stop()` (everything unloads through your
`unload`). A new `world.stream` replaces the old world (its cells go through the old `unload`
first); a mistake in the description is refused with a reason and the old world carries on. A
script's world goes when the script is unloaded. 100,000 cells at most, 16 foci.

**HLOD (stand-ins for far cells).** `khy/Hlod.h` merges every model a cell holds, each at its own matrix, into one mesh (parts with one material become one part; skinned models are left out) and simplifies it (`hlodBake`, `khy::simplifyModel` underneath); `hlodWriteObj` writes the result as OBJ. A script says what a cell holds with `world.contents(cell, {{asset = ..., pos = ..., yaw = ..., scale = ...}, ...})`, and the editor's World panel bakes it (docs/EDITOR.md "The World panel"). `world.hlod { name, cells = {...}, model = "scripts/hlod/x.obj", distance = 400 }` draws a baked stand-in in the game: it goes up while those cells are not all loaded and a focus is within `distance` metres of their outer box, and comes down when they are all in or the focus is farther away (the log says each time; a model that is not there is said once). `HlodOptions::flatColours` bakes the textures to plain colours: each triangle takes the texel under its UVs (`texelColours`, G757: a palette atlas like Synty's keeps its walls, roofs and windows apart; a triangle spanning over half its picture gets the average), rounded to `colourLevels` steps and kept to `maxColours` parts (`texelColours = false` is one average per picture, as before); `HlodOptions::atlas` bakes every opaque material's texture (times its base colour) into one small atlas picture (`atlasCell` pixels per cell, `HlodResult::atlas`, written by `hlodWriteAtlas` as `<name>_atlas.png`) and joins those parts into one, so the stand-in keeps the look of its textures for one texture's cost (a triangle whose picture repeats across it gets its cell's middle colour; alpha cut-outs keep their own parts). Tests: `tests/test_hlod.cpp`.

**Floating origin.** Floats lose precision far from zero (a float step is 1 mm at 10 km and
8 mm at 100 km: physics jitters). `khy::OriginShifter` moves the world instead of the player
travelling out: `update(focusInWorldCoordinates)` returns the shift to apply to everything
(zero most frames), always a whole number of steps (default 1000 m), so nothing is rounded;
`toWorld` and `toLocal` convert in double precision. 100 km of travel keeps every local number
under 3 km and recovers world positions to a centimetre.

**Scenes as cells, no callbacks.** When every cell is a scene, give `scenes = true` instead of `load` and `unload`:
`world.stream{ scenes = true, grid = { prefix = "tile", size = 128, x = { -8, 8 }, z = { -8, 8 } }, loadRadius = 200, unloadRadius = 260 }`.
A cell's scene is its `data` (a grid names its cells after their scenes, so `tile_0_0` is the scene `tile_0_0`; `cells = {{name, data = "yard", ...}}` says it); it is read and parsed on a worker by `scene.loadAsync`, placed at the cell's middle, put in the world as it lands, and `scene.unload` takes it out again. A cell whose scene does not exist fails with the usual retries. Your own `load` or `unload` wins when you give them.

From C++: subclass `StreamBackend` (`begin`, `poll`, `activate`, `unload`) and give it to a
`WorldStreamer`; `addGrid` or `addCell`, `setFocus`, `update(dt)` every frame, `takeEvents()`.

**Loading in the background.** `scene.loadAsync(name, origin, fn)` is `scene.load` off the
main thread (ENG-F64): a worker reads the scene file and parses every model it needs that is
not loaded yet; between frames the scene then goes into the world (the GPU upload, the
placements, the collision bodies; their shapes were built on the worker) and `fn(id, missing)` is called, or `fn(nil, why)`. It returns a
ticket at once (or nil and why when there is no such scene, or the script already has 64
scenes loaded or loading: `maxScenesPerScript`, for `scene.load` too); `scene.cancel(ticket)` drops a
load that has not landed (its `fn` is not called) and `scene.loading()` counts this script's
loads in flight (8 at most). Two worker threads; finished loads land one a frame, oldest first.
Under `KHY_FIXED_DT` (replays, bot duels, tests) a load lands exactly two frames after it was
asked for, the main thread waiting for the worker if it is behind, so the world changes on the
same frame in every run (docs/DETERMINISM.md). C++: `khy::prepareScene` (any thread) and
`khy::finishScene` (main thread), `khy/SceneLoader.h`, on a `khy::BackgroundJobs` pool.

**View direction.** `lookAhead = 40` in `world.stream{...}` (metres, 0 = off) makes cells in front of a focus
that looks somewhere load sooner: up to that many metres (never more than half the distance) are taken off
the distance of a cell straight ahead, none off one beside or behind. The camera focus (`followCamera = true`)
looks where the camera does; `world.focus(id, pos, forward)` gives another focus a direction.
C++: `WorldStreamer::setFocus(id, pos, forward)` and `StreamConfig::lookAhead`.

The collision shapes are built on the worker too: `prepareScene(..., shapeBuilder)` makes the triangle tree of every mesh collision of the models it parsed (`RigidWorld::buildShape`, safe from any thread), and when the scene lands `adoptShape` hands them to the world, so adding the bodies costs next to nothing (4 sheets of 51200 triangles: 110 ms on the main thread before, 0.7 ms now, test `ShapePrebuild`). A model already loaded earlier had its shape built when it was first placed; shapes of Compound bodies (breakable buildings) and height fields are still built where they are added.

Tests: `tests/test_world_stream.cpp`, `tests/test_script_world.cpp`.

## Moods

Every demo sets a mood ([MOODS.md](MOODS.md)): the sky, sun, fog, colour
look and background sound. The skies are CC0 pictures from Poly Haven,
fetched by the build; the sounds are CC0 loops from OpenGameArt in
`assets/ambience/`. Neither is a pack: every demo has them. Try another
with `KHY_MOOD=<name>`.

| Demo | Mood | Sky picture | Sound |
|---|---|---|---|
| `khy_demo` (showcase course) | `clear_day` | Kloofendal 48d Partly Cloudy | `meadow_day` |
| `sandbox` | `clear_day` | Kloofendal 48d Partly Cloudy | `meadow_day` |
| `pet_companion` | `clear_day` | Kloofendal 48d Partly Cloudy | `meadow_day` |
| `sea_demo` | `clear_day` | Kloofendal 48d Partly Cloudy | `meadow_day` |
| `audio_demo` | `clear_day` | Kloofendal 48d Partly Cloudy | `meadow_day` |
| `procedural_demo` | `morning` | Qwantani Mid Morning | `meadow_day` |
| `farm_demo` | `clear_day` | Kloofendal 48d Partly Cloudy | `meadow_day` |
| `platoon` | `clear_day` | Kloofendal 48d Partly Cloudy | `meadow_day` |
| `climb_race` | each mountain's own (`games/climb_race/mountains/`): `morning`, `clear_day`, `golden_hour` (Granite Tower, Random), `sunset`, `overcast`, `misty_morning` | as the mood | as the mood |
| `party` | each minigame's own: `sunset` (the lobby and podium), `clear_day`, `dusk`, `arena_night`, `noon`, `golden_hour`, `playful` | as the mood | as the mood |
| `racing` | each track's own (`games/racing/tracks/`): `golden_hour` (Kompas Speedway), `dusk` (Harbour Run), `noon` (The Quarter Mile), `sunset` (Scrapyard Bowl), `morning` (Pinewood Stage) | as the mood | as the mood |
| `flying_demo` | `clear_day`; the start menu's Sky row: `morning`, `golden_hour`, `sunset`, `stormy` | as the mood | as the mood |
| `goblin_horde` | `sunset` | Qwantani Sunset | `wind_soft` |
| `tennis` | `clear_day` | Kloofendal 48d Partly Cloudy | `meadow_day` |
| `duel` | `arena_night` | Qwantani Night | `night_crickets` |
| `melt_demo` | `dusk` | Qwantani Dusk 2 | `night_crickets` |
| `starter_game` (and every new game), `cookbook`, `jiggle_demo` | `playful` | gradient | none |
| `physics_demo` | `studio` | gradient | none |
