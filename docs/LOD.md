# Levels of detail

ENG-F62. A model far away or small on screen does not need its 12,000 triangles: the engine makes simpler versions of every big
mesh part by itself and draws the one that suits how big each instance is on screen. Nothing to author, nothing to call; it is on
by default.

```
KHY_LOD=0 ./games/my_game          # off, to compare (a developer's switch)
```
`settings.json`: `graphics.autoLod` (true), `graphics.lodBias` (2.0, Settings > Detail distance, `models.lodBias([bias])` in Lua; above 1 keeps detail to greater distances, below 1 drops it sooner; 0.25 to 4;
presets Low 1.0, Medium 1.5, High 2.0, Ultra 3.0),
`graphics.lodBusyCopies` (10000, Settings > Busy scenes, task 194b: in a scene with more model copies than this the detail distance shrinks by
sqrt(limit / copies), never below 1.0 or the set value if that is lower; 0 = off),
`graphics.lodFade` (0: switch at once, the default; up to 1 second of dithered cross-fade) and `graphics.impostors` (true). `KHY_LOD_FADE=0` and `KHY_IMPOSTORS=0`
turn the last two off for comparisons; `KHY_LOD_BUSY=<copies>` (0 = off) overrides the busy-scene limit and `KHY_LOD_FACETED=0` gives flat-shaded
parts no levels (task 194's state). Levels are made the first time a model is small enough to want them, at most
`KHY_LOD_BUILDS_PER_FRAME` models a frame (default 1, 0 = no limit; G402: a flight into a new area built them all in one 63 ms frame);
a model still waiting is drawn at full detail.

## How it works

- **Levels are index lists over the same vertices.** `khy::simplifyIndicesKeepSeams` (meshoptimizer, MIT) only chooses which vertices a
  coarser mesh still uses; it never moves or adds one. A level therefore needs no vertex data of its own, costs one index buffer, and works for
  skinned parts as well as static ones: every vertex that remains keeps its bone weights, so the level skins and blend-shapes exactly like the
  full mesh (docs/FACIAL_ANIMATION.md).
- **Never across a hard edge or a UV seam** (task 194). Only corners equal in every attribute count as one vertex; a collapse never crosses a
  normal or UV seam, and normals and UVs weigh in on where it collapses. Flat-shaded low-poly art (Synty: every face its own normals and palette
  colour) therefore keeps its full mesh, which is what it should do: the old shape-only collapse handed far faces their neighbours' normals and
  colours (a faceted "triangle look", wrong shading, and shadows of the wrong shape, since the shadow passes draw the same level).
  Lesson: docs/lessons/performance/lod-never-collapses-across-hard-edges.md.
- **Faceted levels for flat-shaded and auto-smoothed art** (task 194b). Keeping every seam left Synty pieces at their full mesh in every level,
  and the crowd town (51k copies) fell from 134 to 33-39 fps. When the seam-keeping level falls well short of its target (more than 1.5x the
  triangles asked for), `khy::simplifyIndicesFaceted` tries again and is used when it is at least 20% cheaper: corners at one position with one palette colour (UV within 1/256) are one vertex, so collapses stay inside an area of one colour and
  never cross a colour border, and every corner of a remaining triangle is then, of the original corners at that point, the one whose normal is
  closest to the triangle's own. A merged flat face is lit as a flat face, never with a neighbour's light or colour. A level with more than 3%, 10% or 20% of
  its area lit more than 20, 30 or 40 degrees off its faces (levels 1, 2, 3), on top of the art's own smoothing, is not used (round 2: the
  first round counted auto-smoothing itself as error, so most Synty props, which are auto-smoothed, never got a level). Close up nothing changes: level 1 starts only below
  18% of the view's height (x the detail distance). Lesson: docs/lessons/performance/flat-shaded-lods-pick-the-closest-normal.md.
- **How many levels, how coarse** (`khy::LodSettings`, `khy/LodChain.h`): up to three below the full mesh, keeping about 50%, 25% and 12% of the
  triangles, each allowed to deviate from the original by 0.5%, 1.2% and 3% of the part's size. A part under 400 triangles gets none. A level that is not
  at least 25% cheaper than the one before is dropped, and a part that cannot simplify further draws in full at that level.
- **When a level is used follows from its error.** A level is swapped in exactly when its difference can no longer be seen: error x height in pixels <= 1 pixel
  on a 1080 pixel screen. Level 1 takes over when the model's bounding sphere fills under 18% of the view's height, level 2 under 7%, level 3 under 3%.
  A test measures the surface of each level against the original (`LodChain.EveryLevelStaysWithinItsErrorOfTheOriginalSurface`).
- **No flicker.** An object near a switch size keeps its level until it is 15% past the line (hysteresis).
- **Per view.** The level is worked out for each view's camera (split screen is right) from the instance's bounding sphere and the view's field of view.
- **Everywhere an instance is drawn:** the main pass, the shadow passes (cascades and point lights), instanced batches (instances of a model at the same level are
  one draw) and skinned instances. Khymera ray tracing keeps its own simplified lists.
- **Built when needed.** A model's levels are made the first time one of its instances is small enough to want one, between frames, so a model that
  is only ever seen close up never pays: a few milliseconds once for a model of 10,000 triangles.

## Measured

`tools/morph_test_model.py` writes dense spheres (12,288 triangles) to try it on. Four of them in the sky at level 1 and 2 sizes, LOD on against off,
same frame: 30,722 triangles not drawn (of 49,152), and across about 11,700 sphere pixels three pixels differ by more than 24 of 255 (the
largest difference is 30): the pictures are the same. The numbers for a scene with many models are in `models.lodStats()` / `ModelModule::lodTrianglesSavedLastFrame()`.

```lua
models.lod(instance)      -- the level now (0 = full detail)
models.lodBias([bias])    -- how far full detail reaches (2.0 by default; 0.25..4)
models.autoLod([on])      -- switch it, and say whether it is on
models.lodStats()         -- instances below full detail, triangles saved, impostor cards (last frame)
models.lodFade([seconds]) -- the cross-fade between levels (0 by default: switch at once)
```

## Cross-fades

**By default there is no cross-fade** (`graphics.lodFade` 0, TD-19): a level changes at about one pixel of error, so the switch
doesn't show, and the picture never carries a dither pattern (lesson `feel/no-dither-by-default`). The fade below is an option.

With `graphics.lodFade` above 0, an instance that changes level is drawn at both for that many seconds: the new level in a growing share of its
pixels, the old one in the rest, chosen by a 4x4 ordered-dither pattern on the screen (`khy::lodFadeKeep`, `khy::lodDitherThreshold`,
`model.frag`). No blending: no sorting, and both levels write depth as usual. At every moment each pixel is drawn by exactly one of the two
(`LodChain.ACrossFadeDrawsEveryPixelExactlyOnce`), so nothing shows through and nothing is drawn twice. With TAA on the pattern averages
out to a smooth dissolve; without it it is a fine screen for a quarter of a second.

- Instanced batches and single draws alike; an instanced fading instance is drawn once more, in a batch of the level it leaves.
- The first view only (split-screen views switch at once); the shadow passes switch at once (a shadow's pop is much less visible).
- Changing again in the middle of a fade fades out of whichever level had most of the pixels, so an object on a line does not flicker.
- `models.lodFade([seconds])` reads or sets it in a game; `ModelModule::lodFadingNow()` counts instances fading.

## Impostors

The last stage of a far rigid model can be one card showing a picture of it (Unreal's and Unity's impostors). The pictures are taken
offline by `khy_impostor` (a CPU rasteriser in `khy/Impostor.h`: it runs anywhere, without a GPU, and makes the same files on every
machine): 8 x 8 views over the upper half of a sphere around the model, laid out hemi-octahedrally, 128 pixels each, as colour + coverage
and model-space normals.

```
khy_impostor --out games/my_game/impostors path/to/SM_Env_Tree_01.fbx   # or a folder: every model under it
./khy bake my_game     # task 125: every model in assets/ and models/: levels into the model cache, missing cards into impostors/
```

- `--missing` bakes only models with no card yet; `--lods` also builds every part's levels of detail into the model cache
  (`khy/ModelCache.h`, the default `LodSettings`), so the first time a copy is small enough costs nothing. `./khy bake` uses both
  (`--all` bakes every card again). The editor's LOD panel shows a picked model's levels and bakes its card (EDITOR.md).

- A model in an asset pack is baked with the textures the game finds for it (G109: Synty's meshes name no picture; the game takes
  the pack's atlas and its leaf and trunk pictures from the catalog). `--catalog DIR` names the packs' folder; without it a model
  under a folder named `synty` uses that one. A card says how many of its materials were baked with their picture; a game that
  draws the model with more pictures than its card had leaves the card out (the log says to bake it again) and keeps the mesh
  levels, so a far tree is never drawn in plain colours. A project's own copy of a few pack files with no `Textures` folder is
  looked up by its pack path in every `--catalog` folder (repeatable; `./khy bake` passes `assets/synty`) and in
  `$KHY_ASSETS_DIR`, and baked from that copy. A pack model whose pictures are still not found gets no card at all (the log
  says which; `--allow-plain` writes it anyway): a bake never makes a game look worse. Files with no mesh (animation clips) are
  skipped, not failed.
- A game's `impostors/` folder is searched by the model's file name (`SM_Env_Tree_01.impostor.json` next to `.impostor.png` and
  `.impostor_normal.png`), then the model's own folder. A model with bones gets none (a card cannot move).
- A model with an impostor switches to its card when it fills under 2% of the view's height (about 20 pixels at 1080p:
  `ModelModule::setImpostorSize`), after its mesh levels, and cross-fades into it like any level. The card shows the view nearest the
  camera's direction, turned with the instance, lit by the same PBR as the model from its baked normals, with its cut-out shape.
- Three-view blend (G894, on by default; `ModelModule::setImpostorBlend`, `KHY_IMPOSTOR_BLEND=0` for the nearest view only): the card
  faces the camera and blends the three baked views around its direction (`khy::impostorBlendFor`, barycentric on the frame grid),
  each read where the card's point falls on that view, so a card no longer jumps from view to view as the camera circles it.
  It costs three texture reads instead of one per pixel.
- Depth (G894): `khy_impostor` now bakes each view's depth towards its camera into the normal picture's alpha (1..255 for
  -radius..radius, 0 = not covered; the card's json says `"depth": true`). A blended card then reads each view with one step of
  parallax: the card's point is moved along the view line to the surface that view saw, so a card reads as solid up close and its
  views line up instead of ghosting. Cards baked before keep working without it: bake them again for the parallax.
- Atlas budget (G894): `ModelModule::setImpostorBudgetMb(mb)` (or `KHY_IMPOSTOR_BUDGET_MB`; 0, the default, is no limit) caps the
  GPU memory the atlases take (two RGBA8 pictures with mips each, counted once per atlas). A model whose card would go over it keeps
  its mesh levels and the log names it; `impostorMemoryMb()` says what the loaded atlases take (an 8 x 8 x 128 atlas is about 10.7 MB).
- Cards made while the game runs (G487): `breakable.bakeStatic(ids, file, {card = true})` bakes a card of a house as drawn (its
  wreck too) beside the OBJ it writes, with the same CPU baker (6 x 6 views of 64 pixels by default, about 1.6 MB with mips).
  Such a card names its own switch (`switchAt` in its json, `cardAt` in Lua; `khy::impostorSwitches`): the card takes over once
  the model fills under that share of the view's height (times the detail distance), and the mesh levels under it are stepped
  over, so a house is a card from about 150 m instead of past the draw distance. Cards without it keep the rule above.
- Shadows of a card-level instance come from its coarsest mesh level.
- Cards start far away (a 6 m tree at about 300 m): raise the camera's draw distance (`camera.range(metres)` in Lua,
  `Camera::farPlane` in C++, 100 m by default) or nothing gets far enough to need one.
- `models.lod(instance)` says `ModelModule::impostorLevel()` (4) for an instance shown as a card; `models.lodStats()` counts cards too.

## In the editor

View > Levels of Detail in the editor ([EDITOR.md](EDITOR.md#levels-of-detail-task-125)): the switches live, what
they saved last frame, copies per level, and each copy's level written over it in the scene view.

## Not done

- No blending between the two or three nearest impostor views (the nearest is shown; at 8 x 8 views a far object turning shows a small
  jump between views). Impostors are made per model file, offline; the engine does not bake missing ones at run time.
- Terrain has its own distance LOD (docs/TERRAIN.md); models imported with several hundred parts are levelled part by part, not merged.
- Mesh levels are made at run time (and cached on disk, docs/OPTIMIZATION.md #53).
