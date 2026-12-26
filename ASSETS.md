# Asset folders and naming

Where art, sound and data go, what the engine expects in each folder,
and how it finds your packs whatever you called their folders.

Short version: put 3D packs (models, characters, animations) in
`assets/synty/`, put 2D packs (menu and HUD sprites, icons) in
`assets/sprites/`, keep the folder names you downloaded them with, and
run `khy_assets` to see what the engine found and what each game still
needs.

## The folders

Everything under `assets/` in the repository, and next to the games in a
download:

| Folder | What goes in it | In git? | Who reads it |
|---|---|---|---|
| `assets/synty/` | Your 3D art packs: models (`.fbx .obj .gltf .glb`), their textures, Synty Sidekick parts (`.sk`), animation packs. Any vendor, not only Synty | **No**, ignored: packs are licensed to you | Every demo with art (`khy::AssetCatalog`) |
| `assets/unity-store/` | Unity Asset Store packs you bought, unpacked without Unity (`<pack>/Assets/...`, each file's `.meta` beside it). See "Unity Asset Store packs" below | **No**, ignored: packs are licensed to you | Point `KHY_ASSETS_DIR` or a game at a pack folder; `khy_model_info` |
| `assets/sprites/` | Your 2D packs: menu and HUD sprites, icons, cursors (`.png .tga .jpg .bmp`) | **No**, ignored, except its README | Menus and HUDs (`<img src="sprite:NAME"/>`, `khy::SpriteCatalog`) |
| `assets/animations/` | `UAL1_Standard.fbx`, the mannequin and its clips (Quaternius, CC0). `UAL2.fbx` may sit next to it | Only `UAL1_Standard.fbx` and `starter/` (five CC0 clips of volume 2, used when `UAL2.fbx` is not there) | Every demo with people in it |
| `assets/prompts/kenney/` | Controller pictures for the controller connected card (Kenney, CC0) | Yes | Controller connected card (docs/INPUT.md) |
| `assets/prompts/xelu/` | Controller and keyboard button glyphs (Xelu, CC0) | Yes | Button prompts (docs/INPUT.md) |
| `assets/fonts/` | Noto Sans and Noto Color Emoji (OFL) | Yes | All text |
| `assets/sounds/` | Your sound packs: the files `tools/sounds/map_sounds.py` picked from them, and `sound_events.yaml`, which event plays which file. See docs/AUDIO.md "Sound library" | **No**, ignored: packs are licensed to you | Every impact, step, menu sound, shot and ambience (`khy::SoundLibrary`) |
| `assets/ambience/` | Looping background sounds (`.flac`, `.wav`, `.mp3`), named after what they are (`wind_soft.flac`) | Yes (CC0 only) | Moods (docs/MOODS.md) |
| `assets/moods/` | Mood files: sky, sun, fog, look (`<name>.yaml`) | Yes | Every demo (docs/MOODS.md) |
| `assets/branding/` | The Khymera Engine and Kreative Kompas logos, the app icon and banner | Yes | Window icon, intro, README |
| `assets/textures/` | Small test images the engine's own tests use | Yes | Tests |
| `bin/runtime/assets/skies/` | HDR sky pictures (Poly Haven, CC0), downloaded when you configure the build, straight into the build folder | No | Moods |

Music and sound-effect packs have no folder yet: the engine doesn't load
audio packs on its own. `khy_assets` says so when it finds one.

### Free assets only

`cmake --workflow --preset cc0` builds with the free CC0 assets only: none of the licensed folders above
(`assets/synty`, `assets/unity-store`, `assets/sprites`, `assets/sounds`, `assets/animations/mixamo`,
`assets/animations/synty`) is looked for, and `KHY_ASSETS_DIR` and the other settings are ignored. Setting
`KHY_ASSETS_CC0=1` in the environment does the same for any build (for a test or a check). Details:
[BUILDING.md, "Two ways to build"](BUILDING.md#two-ways-to-build-free-cc0-assets-only-or-your-own).

### Somewhere else on your disk

You don't have to copy packs into the repository. Point the engine at the
folder that holds them:

```bash
KHY_ASSETS_DIR=~/Synty ./games/racing            # 3D packs (KHY_SYNTY_DIR also works)
KHY_SPRITES_DIR=~/SyntyUI ./games/starter_game   # 2D packs
KHY_ANIMATIONS_DIR=~/anims ./games/duel          # UAL1_Standard.fbx and UAL2.fbx
```

If the build folders are on another disk than the repository, the program cannot find `assets/` by walking up from itself. Give it the
folder that holds `assets/` (the repository, or `assets/` itself) once, for every asset kind:

```bash
KHY_ASSET_ROOT=/data/khymera-engine ./khy editor     # finds /data/khymera-engine/assets/synty, .../samples, .../scenes ...
```

A root that is not a folder is said so in the log (`KHY_ASSET_ROOT is '...', which is not a folder`) and shows in the list of places a
demo reports it looked. The per-kind variables above still come first.

Without these the games look for `assets/synty` (and `assets/sprites`,
`assets/animations`) in the runtime folder (`bin/runtime/`; the folder you
start them from only when it has the compiled shaders) and up to five
folders above it. From a build's `bin/runtime/` that reaches the folder the
repository sits in, so `khymera-engine/assets/synty` is found from
`khymera-engine/worktrees/integration/build/bin/runtime/`, and from a download
unpacked into `khymera-engine/play/`. When nothing is found
they say where they looked.

Files only some of those folders have are looked for one by one, in every
folder on the way up (`khy::findAssetFile`): the nearest
`assets/animations` is often the game's own `runtime/` copy with only
`UAL1_Standard.fbx` in it, and `UAL2.fbx`, `UAL2_RM.fbx` and `mixamo/` are
then still found in `khymera-engine/assets/animations` above it, from
`khymera-engine/play/` and from `khymera-engine/build-release/bin/` alike, with no
environment variable. A folder set with `KHY_ANIMATIONS_DIR` is tried
first; what it lacks is still found further up.

## Folder names don't matter

Keep packs exactly as they came out of the zip. All of these are found
as the same pack:

```text
assets/synty/POLYGON_Street_Racer/                 the short name
assets/synty/POLYGON_Street_Racer_SourceFiles_v3/  the download's name
assets/synty/PolygonStreetRacer/                   no underscores
assets/synty/Street Racer stuff/                   your own name: found by its files
assets/synty/Synty/POLYGON_Street_Racer_v3/        packs inside a folder of their own
```

How it works (`khy/KnownPacks.h`):

1. **By name.** The engine drops the download's suffix (`_SourceFiles`,
   `_Source_Files`, `_Source_Sprites`, `[Source]`, `[Pro]`, `_Unity_2022…`,
   `_Unreal…`, a `(1)` from a second download), a version (`_v3`),
   capitals, spaces and punctuation, and compares what is left:
   `POLYGON_Street_Racer_SourceFiles_v3` and `polygon street racer` are
   both `polygonstreetracer`.
2. **By its files.** A folder whose name isn't a pack the games know is
   searched for files only that pack has (the "markers" in
   `engine/src/KnownPacks.cpp`, such as
   `PolygonStreetRacer_Veh_Tex_01_Race_Purple.png`). So a folder you
   renamed to anything still works.
3. **Packs in a folder.** A folder that isn't a pack but holds packs
   (`Synty/POLYGON_Town`, `Synty/POLYGON_Nature`) is looked into, one
   level down.

One rule keeps big libraries fast: a folder named the way Synty names
packs (`POLYGON_…`, `SIDEKICK_…`, `ANIMATION_…`, `INTERFACE_…`) is the
pack its name says and is never searched. `POLYGON_Casino` is Casino; a
game that wants two packs out of seventy reads two.

Inside a pack, any layout works: `FBX/`, `Models/`, `SourceFiles/`,
`Source_Files/`, `_SourceFiles/`, characters in their own folder,
textures anywhere in a folder called `Textures`. OBJ copies of FBX files
are ignored (FBX carries more). Unreal-only packs (`.uasset`) and
Unity packages that weren't unpacked can't be read; `tools/fetch_assets.sh`
unpacks `.unitypackage` files for you.

## Naming conventions

The engine sorts what it finds by file-name prefix, Synty's own
convention. Your own art can use the same prefixes to land in the right
category in the sandbox's asset lists:

| Prefix | Means | Example |
|---|---|---|
| `SK_` | A skinned character (has bones) | `SK_Character_Father_01.fbx` |
| `SM_Chr_` | A character part: hair, hat, attachment | `SM_Chr_Attach_Male_Hair_01.fbx` |
| `SM_Bld_` | A building or building piece | `SM_Bld_Shop_01.fbx` |
| `SM_Prop_` | A prop | `SM_Prop_Crate_01.fbx` |
| `SM_Env_`, `SM_Generic_` | Ground, trees, rocks, roads | `SM_Env_Tree_01.fbx` |
| `SM_Veh_` | A vehicle or vehicle part | `SM_Veh_Car_Muscle_01.fbx` |
| `SM_Wep_` | A weapon | `SM_Wep_Sword_01.fbx` |
| `FX_` | An effect mesh | `FX_Bullet_Trail_01.fbx` |
| `A_` | An animation clip | `A_Run_F_Masc.fbx` |
| `<Pack>_Texture_01` | The pack's colour atlas; `_02`…`_10` are recoloured versions | `PolygonTown_Texture_01_A.png` |
| `ICON_` | An icon (sprite packs) | `ICON_Map_Fire.png` |
| `SPR_` | A sprite: bar, frame, background (sprite packs) | `SPR_Background_Bar_Horiz.png` |

A sprite's name is its file name without the extension. Its category is
the folder it's in (`Icons_Map`), and its pack is the top folder in
`assets/sprites` (loose images there are pack `sprites`).

## Material maps

Next to its colour texture, a model's material can have a normal map, a
roughness map and a metallic map. The engine finds them the same way as
the colour texture: by file name, also in a folder called `Textures`.

In an FBX file the normal map is the material's `NormalMap` slot (a
`Bump` map is a height map and is ignored). PBR materials also give
their roughness and metallic maps and numbers; older Phong materials
keep the engine's defaults (roughness 0.8, metallic 0).

In a glTF file (`.gltf` or `.glb`) the material's metallic-roughness block
gives the colour, metallic and roughness numbers and maps, and
`normalTexture` the normal map. glTF keeps roughness (green) and metallic
(blue) in one image; the engine splits it into two grey maps when it
loads the model. Images inside a `.glb` or as data URIs are read from
the file itself; a `.gltf` finds its images next to it, or by file name
like an FBX's. Not read yet: morph targets, emissive, alpha modes,
`KHR_texture_transform` and the `KHR_materials_*` extensions; files that
need Draco or meshopt mesh compression, or KTX2/WebP-only textures,
are refused with a message saying so (export without them).

In an OBJ's `.mtl` file: `norm` is the normal map, `map_Pr` and `map_Pm`
are the roughness and metallic maps, `Pr` and `Pm` are the numbers.
`bump` is ignored.

Normal maps use the OpenGL convention: green points up. A DirectX-style
map (green pointing down) looks lit from below; flip its green channel.
Roughness and metallic maps are grey images read from the red channel; a
map replaces its number.

A texture variant such as `_Texture_02` replaces only the colour
texture, and that model is then drawn without its other maps.

## Unity Asset Store packs

Unity packages (`.unitypackage`) are gzip tar files, so they unpack
without Unity:

    python3 tools/unity_store/unpack_unitypackage.py \
        ~/.local/share/unity3d/"Asset Store-5.x" assets/unity-store

Each package becomes `assets/unity-store/<package name>/Assets/...` with
the paths it came with, and Unity's import settings for each file beside
it (`<file>.meta`). The folder is git-ignored: these packs are licensed to
you. Their C# scripts are for reading only; engine code that learns from
them is written from scratch.

FBX files, textures and sounds load as they are. What Unity keeps in its
own formats is turned into ours by

    python3 tools/unity_store/unity_import.py assets/unity-store   # needs PyYAML

which writes, next to each source:

- `<model>.fbx.khy-clips.json`: the model's **clip list** (below), from
  the clip settings in the FBX's `.meta`.
- `<name>.controller.khy-graph.json`: an Animator Controller as plain
  data: parameters, layers (mask, additive), states with their clip or
  blend tree, transitions (conditions, fade, exit time), any-state and
  sub-machines. A starting point for a game's state machine
  (docs/STATE_MACHINES.md) driving an AnimPlayer
  (docs/ANIMATION_PLAYER.md); nothing loads it on its own.

A script loads a model from an unpacked pack by name, like a Synty asset
(task 175b): `models.load("unity:Low Poly Medieval Weapons/PT_Longsword")`
is the first file named `PT_Longsword` (or `PT_Longsword_01`..., or with a variant letter:
`PT_Longsword_01_a`, task 202; the first variant wins, `PT_Sword_01_b` asks for one) in any
folder of the pack whose folder name holds "Low Poly Medieval Weapons",
with the textures its `khy-materials.json` gives and the import scale its
`.meta` asks for. The engine looks in `assets/unity-store` up from the
runtime folder, or `KHY_UNITY_STORE_DIR`.

Two more tools turn the rest into our formats, one file per pack:

    python3 tools/unity_store/unity_materials.py assets/unity-store
    python3 tools/unity_store/unity_particles.py assets/unity-store   # needs PyYAML

- `<pack>/khy-materials.json`: the albedo texture each of the pack's
  materials (`.mat`) shows, by material name, and per model the FBX
  material names Unity remaps to them. A store FBX often remembers a
  texture path from the artist's machine, or none; Unity shows what the
  `.mat` says. `ModelLoadOptions::textureOverride` (asked for every
  material by name; a non-empty path wins over the file's) is how a game
  uses it: plugins/unity_import does.
- `<pack>/khy-effects.json` and `khy-effects-report.json`: every particle
  system in the pack's text prefabs rebuilt as `khy::ParticleLibrary`
  effects (docs/PARTICLE_EFFECTS.md), and for each one what every Unity
  system became and what was left out. Our particles draw kinds (smoke,
  spark, glow, flake, ring), not textures, so the look is close, not the
  same. Prefabs saved in Unity's binary format are not read yet.

[plugins/unity_import](../plugins/unity_import/README.md) (the start of a plugin, no longer a demo) shows a
library unpacked this way: clips on their own skeleton and on our
mannequin, every model, the animal packs roaming, and the effects.

### Animation-only files

An FBX with bones and clips but no mesh (a clip pack such as
`HumanM@Walk01_Forward.fbx`, or the CMU mocap library's ASCII FBX 6.1
files) loads with `ModelLoadOptions::allowNoMeshes = true`; without it
`loadModel` refuses a file with nothing to draw. `khy_model_info` always
allows it, so it shows the bones and clips of any file.

### Clip lists

Many store packs keep one long take per file and let Unity cut it into
clips by frame range (an animal's idle, walk, run and death in one
timeline), or rename "Take 001" to "Walk". `<file>.khy-clips.json` beside
the model does the same in the engine:

```json
{ "fps": 30,
  "clips": [ { "name": "Wolf_Idle", "take": "Take 001", "first": 0,   "last": 170 },
             { "name": "Wolf_Walk", "take": "Take 001", "first": 230, "last": 264 } ] }
```

With a list, the model gets exactly the clips it names, cut from the named
take (a file with one take uses it whatever the list calls it). Frames
count on the file's timeline at `fps` (per clip, or for the whole list;
left out = the file's own frame rate, which is what Unity's frame numbers
mean). Other fields (`loop`, `mirror`, `rootMotion`, `events`) are kept
for games and tools; the loader doesn't use them. A list that doesn't
parse is ignored. `ModelLoadOptions::clipList = false` loads the takes as
they are. The model cache knows about the list: changing it makes the
next load parse the FBX again.

## Model cache

What the engine makes of an FBX file (meshes, skeleton, clips sampled to
frames, bounds) is kept in `~/.cache/khymera-engine/models` (Windows:
`%LOCALAPPDATA%`), named by a hash of the file's bytes and of the load
options that change the result. The next load reads that instead of
parsing the FBX again. Resolved texture paths are not kept: the strings the
file writes are, and they are looked for beside the file being loaded, with
this load's options, every time. So two copies of one model (a game and its
export) each use their own textures, and a pack moved to another folder
still finds its atlas. A path a model file writes is followed only inside the
model's own folders (its project or `assets/` folder, else the folder above
its own, and the load's search folders): never to the artist's PC or another
copy of the game. glTF files and OBJ files are not cached (glTF already loads about
as fast; an OBJ's `.mtl` is another file). Cooked art
([COOKED_ART.md](COOKED_ART.md)) is never cached. `KHY_MODEL_CACHE=0`
turns it off, `KHY_MODEL_CACHE=<dir>` moves it, and deleting the folder
is always safe. The same folder keeps each mesh's levels of detail
(`.kkl`, index lists only), so the simplify that ModelModule runs the
first time a model is small on screen happens once per machine, not
once per start.

## Pipeline cache

Compiled GPU pipelines are kept in `<user cache>/khymera-engine/pipelines`, one
file per GPU and driver version (docs/OPTIMIZATION.md #57), so later starts
and effects first seen mid-game skip compiling. A file from another GPU or
driver, or a damaged one, is ignored and rewritten. `KHY_PIPELINE_CACHE=0`
turns it off, `KHY_PIPELINE_CACHE=<dir>` moves it, and deleting the folder
is always safe.

## Compressed textures

`khy_texcook` writes a BC7-compressed copy of each texture next to it,
in a KTX2 file of the same name (`Wall.png` -> `Wall.ktx2`):

    ./build/bin/tools/khy_texcook games/my_game/models     # every image under the folder
    ./build/bin/tools/khy_texcook --linear Rock_Normal.png # data, not colour (see below)

The engine then loads `Wall.ktx2` wherever it would have loaded
`Wall.png`: a quarter of the GPU memory and bandwidth (8 bits a texel
instead of 32), a smaller file, and no mips to make at load (they are
cooked in, made the same way the loader makes them, cutout fix
included). A 2048 x 2048 colour texture goes from 21.3 MB to 5.3 MB and
cooks in about a second on 4 cores. Files already up to date are
skipped; `--force` cooks them again.

- **Colour or data.** Colour textures are compressed in sRGB, normal,
  roughness and metallic maps as plain numbers. Without `--colour` or
  `--linear` the name decides (`normal`, `nrm`, `rough`, `metal`,
  `_orm` mean data). A wrong guess only costs the copy: the engine
  checks, warns and loads the original image instead.
- **GPUs without BC7** (most phones; `KHY_TEXTURE_BC=0` forces it) still
  load the `.ktx2`: it is decoded to RGBA8 once at load.
- `KHY_TEXTURE_KTX2=0` ignores every `.ktx2` twin (to compare).
- **The texture cache** does the same without a cook step: every image
  the engine decodes (pack art, its own assets, images inside `.glb`
  files) is cooked to BC7 on a background core and kept in
  `~/.cache/khymera-engine/textures` (Windows: `%LOCALAPPDATA%`), named by a
  hash of the image's bytes. From the next start it loads like a twin:
  on soucouyant the demos' images took 3,362 ms to decode and mip, 16 ms
  cooked. A twin next to the file still wins. `KHY_TEXTURE_CACHE=0` turns
  it off, `KHY_TEXTURE_CACHE=<dir>` moves it. Cooked art
  ([COOKED_ART.md](COOKED_ART.md)) is never cached: it would put the art
  on disk in a form anyone can lift. Deleting the folder is always safe.
- `khy_cook` encrypts `.ktx2` files like any other art
  ([COOKED_ART.md](COOKED_ART.md)).
- **ASTC for phones** (ENG-F60): `khy_texcook --astc` writes
  `Wall.astc.ktx2` (ASTC 4x4, 8 bits a texel, near BC7's quality;
  `--astc=6x6` is 3.56 bits a texel, half the size and softer), with Arm's
  astc-encoder. A GPU that samples ASTC (most phones; no desktop GPU does)
  loads the `.astc.ktx2` first, everything else the BC7 `.ktx2`. Ship both
  for a game that runs on both; a GPU without ASTC that only finds the
  ASTC copy decodes it to RGBA8 at load. `KHY_TEXTURE_ASTC=0` ignores ASTC.
  `--astc=auto` picks 6x6 for colour and 4x4 for data and normal maps (names with Normal, Rough, Metal, AO, or `--linear`): what a phone
  package should use (G461; BC7 is 8 bits a texel, 6x6 is 3.56, and the Adreno phones sample both).
- BC7, ASTC (4x4, 6x6) and plain RGBA8 KTX2 files load (no Basis
  supercompression yet).

## Texture streaming

Models' textures stream (ENG-F61, after Wicked Engine's, MIT): a texture
with a KTX2 copy (a `khy_texcook` twin, or the texture cache's copy from
an earlier start) loads only its small mips at first, the ones that fit
64 KB. While drawing, the model shader notes which resolution each
material needed on screen (one pixel in sixteen writes a bit into a
small buffer). The engine reads that a frame later and loads the finer
mips on a background thread; the upload happens on the frame, at most
32 MB a frame. Mips nothing has wanted for 255 frames are dropped again,
after 4 frames when video memory runs short (past 80% of the GPU's
budget, or past the player's cap).

A far-away crate keeps a 128 px texture instead of its 2048 px one:
21 KB on the GPU instead of 5.3 MB.

Player settings (Settings > TEXTURES, `settings.json` `graphics.*`):

| Setting | What it does |
|---|---|
| Stream textures (`textureStreaming`, on) | Off loads every texture whole, as before |
| Texture detail (`textureDetail`, 0.25..1) | Scales what the screen asks for: 0.5 keeps textures at half the resolution, a quarter of the memory |
| Texture memory (`textureMemoryMb`, 0 = auto) | A cap on what streamed textures hold; past it, nothing loads finer and unwanted mips go fast |

- `KHY_TEXTURE_STREAMING=0` turns it off (to compare);
  `KHY_TEXTURE_STREAMING_LOG=60` logs every 60 frames how much is on the
  GPU against what every texture whole would take.
- What streams: the albedo, normal, roughness and metallic maps of
  models' own materials. Texture variants (`textureOverride`), impostor
  cards, terrain, sprites and UI images load whole.
- An image with no KTX2 copy yet loads whole the first time (and the
  texture cache cooks one); from the next start it streams. Cook with
  `khy_texcook` to stream from the first start.
- GPUs whose fragment shaders can't write buffers (rare) load everything
  whole.

## Sprites in menus and HUDs

Any RmlUi document (menus, HUDs, the settings panel) shows a sprite by
name:

```html
<img src="sprite:ICON_Map_Fire"/>
<img src="sprite:INTERFACE_Apocalypse_HUD/SPR_Background_Bar_Horiz"/>   <!-- when two packs share a name -->
```

The name is looked up in the sprite folder (`khy::resolveSprite`), so a
document doesn't need to know where the pack sits. An unknown name logs a
warning and draws nothing. In a baked download the sprites are cooked
like the rest of the art and load the same way.

## What each game needs

Every game runs without its packs: blocks and plain colours stand in, and
the game says which pack it missed. With the packs:

| Game | Packs |
|---|---|
| racing | POLYGON_Street_Racer, POLYGON_Nature |
| flying_demo | POLYGON_StuntPlane, POLYGON_Town |
| party | POLYGON_City_Characters |
| tennis | POLYGON_Shops (racket and ball), Universal Animation Library 2 |
| duel | Universal Animation Library 2, Universal Animation Library (optional: the kick, dodges and body hits) |
| goblin_horde | POLYGON_Goblin_War_Camp, POLYGON_Dungeon_Pack, POLYGON_Fantasy_Rivals, POLYGON_Fantasy_Characters, Universal Animation Library 2, Universal Animation Library (optional: kicks and spells) |
| farm_demo | POLYGON_Farm, POLYGON_Dogs, Farm Animals Animated by Quaternius |
| biomes | POLYGON_NatureBiomes_MeadowForest, POLYGON_NatureBiomes_AlpineMountain, POLYGON_NatureBiomes_AridDesert |
| pet_companion | POLYGON_Dogs, POLYGON_Town, Farm Animals Animated by Quaternius (the pug) |
| platoon | POLYGON_Prototype |
| jiggle_demo | POLYGON_Prototype, POLYGON_City_Characters, POLYGON_Fantasy_Characters |
| khy_demo | POLYGON_Town, POLYGON_Nature, Universal Animation Library 2 |
| sandbox | POLYGON_Town |
| kreative_destruction | POLYGON_Construction, POLYGON_Town, POLYGON_Office, POLYGON_Shops, POLYGON_Street_Racer (and single props from about 20 more POLYGON packs, listed in its assets/MANIFEST.md) |
| chaos_buddies | POLYGON_Construction, POLYGON_BattleRoyale, POLYGON_Office, POLYGON_Icons, POLYGON_NatureBiomes_MeadowForest, POLYGON_Town, POLYGON_NatureBiomes_AlpineMountain, POLYGON_Scifi_Space, POLYGON_Shops, POLYGON_Dungeons_Realms, POLYGON_Street_Racer, POLYGON_Prototype, POLYGON_Nature, POLYGON_Dungeon, POLYGON_Kids, POLYGON_Casino, POLYGON_Viking_Realm, POLYGON_Spy_Kit, POLYGON_Horror_Carnival (the full list with every file: games/chaos_buddies/assets/MANIFEST.md) |

`khy_assets needs` prints this list from the engine itself, so it is
never out of date. Games not listed use only what ships in the
repository (the mannequin, the fonts, the button glyphs).

## khy_assets: what did the engine find?

```bash
./tools/khy_assets                      # your asset and sprite folders (as the games find them)
./tools/khy_assets ~/Synty ~/SyntyUI    # these folders
./tools/khy_assets needs                # what every game needs
./tools/khy_assets needs racing         # what one game needs
```

It lists every folder with the pack it is (and whether it was recognised
by name or by its files), what kind of pack it looks like when it's not
one the games use (characters, animations, models, sprites, audio, an
Unreal project), where it belongs if it is in the wrong folder, and a
line per game with `ok` or `MISSING` for each pack. For example:

```text
Asset folder: /home/kees/Synty
  POLYGON_Street_Racer_SourceFiles_v3          POLYGON_Street_Racer; used by racing
  my planes                                    POLYGON_StuntPlane (by its files); used by flying_demo
  POLYGON_Casino_SourceFiles_v5                not a pack the games use (Models, 3104 files)
  INTERFACE_Apocalypse_HUD_Source_Sprites_v3   INTERFACE_Apocalypse_HUD; no game uses it yet; belongs in assets/sprites
  10 Ambient RPG Tracks                        not a pack the games use (Audio, 24 files); the engine doesn't load this kind of pack

What the games need:
  racing         ok POLYGON_Nature, ok POLYGON_Street_Racer
  tennis         MISSING POLYGON_Shops, ok Universal Animation Library 2
```

Run it before a bake (the bake script runs it for you): what is missing
here is missing in the download.

## Getting packs from the asset share

`tools/fetch_assets.sh` downloads packs from Kees's share into the right
folder (3D packs to `assets/synty`, `INTERFACE_*` sprite packs to
`assets/sprites`), one zip at a time. The share's link is private and
never in the repository: set `KHY_SHARE_HASH` first.

```bash
tools/fetch_assets.sh --list
tools/fetch_assets.sh POLYGON_Town INTERFACE_Apocalypse
```

## Adding a pack the games know about

When a game starts using a new pack, add a row to the table in
`engine/src/KnownPacks.cpp`: its name, kind, folder, one or two marker
files only it ships (ideally files the game loads), the games that use
it and a few words on what for. `khy_assets` and the bake's check come
from that row; add the pack to this page's table too. Then ask for the pack by that name
(`AssetCatalog::find(name, { "POLYGON_X" })`, `onlyPacks`,
`findPackFile`), never by building a path from a folder name.
