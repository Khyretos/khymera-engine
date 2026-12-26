# Lightmaps for still levels (task 87)

A lightmap is light baked once onto the surfaces of things that never move: each surface gets a second set of
texture coordinates into one shared picture (the atlas), and each texel of that picture holds the light that
reaches that spot from the sun, the sky and the lamps, shadows included.

It is an **option** for levels or parts of levels that never change: the tennis park, a fixed indoor map, a
showroom. Live light and the light probes stay the default, because most Khymera worlds change while you play
(digging, building, destruction, day and night), and baked surface light is wrong as soon as anything moves.
See [Rendering and looks](RENDERING_PRINCIPLES.md), section 6, for why.

## Step 1: the baker

`khy/Lightmap.h`, all on the CPU:

1. **Gather** the still meshes: `khy::lightmapMesh(model, matrix)` turns a loaded model into world-space
   triangles. Skinned meshes are left out (they move).
2. **Unwrap** with [xatlas](https://github.com/jpcy/xatlas) (MIT): `khy::layoutLightmap(meshes, options)` cuts
   every mesh into charts and packs them into one atlas, `texelsPerMeter` texels a metre (8 = one texel each
   12.5 cm), at most `maxSize` texels a side (the charts are scaled down to fit), `padding` texels between charts.
   xatlas splits vertices along chart seams, so each mesh comes back with its own vertex list: `from[v]` says
   which input vertex output vertex `v` copies, `uv[v]` is its place in the atlas (0..1).
3. **Bake** with the engine's own CPU rays (tinybvh, `khy/SoftwareBvh.h`):
   `khy::bakeLightmap(meshes, layout, lights, options)`. Each texel a triangle covers gets its world point and
   facing from that triangle; then
   - the **sun**: one shadow ray toward it, times how squarely the surface faces it;
   - each **lamp**: one shadow ray, times the engine's own lamp fade (`khy::lampFalloff`, so a baked lamp reaches
     exactly as far as the live one);
   - the **sky**: `skyRays` rays, cosine weighted over the surface's half of the sky; the share that gets out,
     times the sky colour (open ground gets all of it, the ground under a table little).

   The same `seed` bakes the same picture whatever the number of threads.
4. **Dilate**: `khy::dilateLightmap(image, passes)` spreads light into the padding round each chart, so a filtered
   read at a chart's edge never mixes in black.
5. **Save**: `khy::writeLightmapHdr(image, "lightmaps/park.hdr")` writes linear light as a Radiance `.hdr`.

```cpp
std::vector<khy::LightmapMesh> still = { khy::lightmapMesh(court, courtMatrix), khy::lightmapMesh(stand, standMatrix) };
khy::LightmapLayout layout = khy::layoutLightmap(still, { .texelsPerMeter = 8.0f });
if (!layout.error.empty()) return; // says which mesh and why
khy::LightmapLights lights;        // sun, sky and lamps; defaults: a high afternoon sun and a blue sky
khy::LightmapImage light = khy::bakeLightmap(still, layout, lights);
khy::dilateLightmap(light, 4);
khy::writeLightmapHdr(light, "lightmaps/park.hdr");
```

What is baked is the light that **arrives** (no bounce yet): the lit shader will multiply it by the surface's own
colour. One bounce is a later step, if the A/B asks for it.

## Step 2: drawing with it

What the lit shader draws with is not the baked light itself but a **mask**: how much of the light gets through.
`khy::bakeLightmask(meshes, layout, sunDirection, options)` bakes, per texel,

- **red**: the share of the sun's disc the spot sees (`sunRays` rays spread over `sunAngle` degrees round the sun,
  so shadow edges are soft as under the real sun; 0 where the surface faces away);
- **green**: the share of the sky it sees (`skyRays` cosine-weighted rays, as in step 1).

`khy::writeLightmaskPng` saves it as an 8-bit PNG, the shares stored as they are (the engine loads it as data, not as
a colour picture). So the live sun keeps its colour and strength, the sky keeps its own, day and night can still
change both; only where the sun **is** is baked.

`khy::lightmappedParts(model, mesh, placed)` cuts each part of a model along the atlas's seams (xatlas adds
vertices there) and gives each vertex its place in the atlas. `ModelModule::setLightmap(instance, parts, maskFile)`
draws that copy with them:

- the copy's own vertex buffers carry the lightmap uv in the slot the grid overlay uses (a lightmapped copy draws no
  overlay), and its mask is bound where the overlay picture goes; `material.z = -1` tells `model.vert` and
  `model_main.glsl` so;
- in `pbr_common.glsl` the key light's shadow is `min(live, baked)`: still things' shadows come baked (sharp at any
  distance, no cascade edges), and moving things (players, a ball) still cast theirs through the live shadow map;
- the sky's light is times the baked sky share (dark under benches and stands, in corners).

Live lamps stay live. A lightmapped copy is drawn on its own (no instancing, no levels of detail) and counts as
deformed in model space; `clearLightmap` (or `setDeformedVertices` with nothing) takes it back. Skinned models are
refused: they move. Leave out models with cut-out materials (leaves, fences drawn as cards): the bake's rays see their
cards as solid, and a lightmapped copy's live shadow is drawn without the cut-out.

**One call:** `ModelModule::bakeLightmaps(instances, request)` does all of it for a set of still copies where they
stand: the meshes, one atlas, the mask, dilation, the PNG, `setLightmap` on each. `request.reuse = true` loads the
PNG baked before instead (a shipped level: the unwrap comes out the same for the same copies and options). Baking
again under the same file name moves every copy over to the new picture.

From Lua:

```lua
-- bake once (in the editor or a dev run); the sun is the key light as it stands
models.lightmap({court, standNorth, standSouth, benches}, {file = "lightmaps/park.png", texelsPerMeter = 8})
-- in the game: load what was baked
models.lightmap({court, standNorth, standSouth, benches}, {file = "lightmaps/park.png", bake = false})
```

**Levels built in code** (meshes of `khy::Vertex` drawn by `khy::DynamicMeshRenderer`, as the tennis park is):
`khy::lightmapMesh(vertices, indices)` makes the lightmap mesh, `khy::lightmappedVertices(vertices, placed, out,
outIndices)` cuts it along the seams (each vertex keeps its colour and normal; its uv becomes its place in the atlas),
and `DynamicMeshRenderer::setLightmap(maskFile)` draws it with `lightmapped.frag` (cube.vert's vertices, the mask as
set 2). Every mesh on the same file shares one copy of the picture; a newer file (a new bake) is loaded anew.

**The tennis park A/B.** `KHY_TENNIS_LIGHTMAP=1` bakes the ground and the stands at start (the key light as the sun)
into `KHY_TENNIS_LIGHTMAP_FILE` (default `lightmaps/tennis-park.png`) at `KHY_TENNIS_LIGHTMAP_TEXELS` a metre
(default 4) and draws them with it; `KHY_TENNIS_LIGHTMAP=load` draws with the file baked before; unset is live light
as before. The log says `lightmap: the park baked into ... (W x H texels, N a metre) in T ms`. The wires (too thin)
and the fences (see-through) stay live.

**Where it saves time.** The sun's shadow map still holds every caster (moving things standing in a stand's shade
stay shaded); what a lightmap wins is the look (sharp far shadows, sky occlusion the probes are too coarse for) and
it makes the next step possible: leaving still casters out of the shadow map's far cascades. The tennis-park A/B
measures both.

## Step 3: in the editor

The light panel's probe column has a **Lightmap** part: how fine (texels a metre), how many sky rays, the file's
name, and **Bake lightmap**: every model copy a lightmap suits (`ModelModule::stillInstances`: shown, no skinned
parts, no cut-out or see-through materials, not dented or broken) is baked into `lightmaps/<name>.png` in the game's
folder, with the key light as it stands, and drawn with it at once. **Clear lightmap** takes them back to live light
(the file stays). It does not know what the game moves: a crate the game pushes later keeps its baked shading where it
stood, so bake a level's still things, not its props.

## Kept with the level

**Bake lightmap** also writes `lightmaps/<name>.lightmap.json` beside the picture (`khy::LightmapRecord`,
`khy/Lightmap.h`):

```json
{ "picture": "level.png", "scene": "town1", "texelsPerMeter": 4, "maxSize": 4096, "padding": 2,
  "copies": ["3f2b8c1e-...", "..."],
  "places": [{ "key": "main.lua#3", "model": "models/crate.glb", "place": [1, 0, 0, 0, "...16 numbers"] }] }
```

- `scene` is the scene that was open (`""`: the game's own world, no scene file);
- `copies` are the baked copies' entity ids ([UUIDs](UUIDS.md)), in the bake's order. Only copies with an id that is
  the same on every run are baked: a script's copy (by its script and spawn number) or the editor's (saved with it);
  a copy the game's C++ makes is left out. So is a copy its script moves, shows, hides, animates or nests after spawning it (`models.move`, `play`, `setParent` ...):
  where it stands in the editor is not where it stands in the game. Also left out: a copy its script spawned more than
  5 s of play after the scripts started (`ScriptModule::spawnedInPlay`: made by the game as it runs, like a crate's
  ring), and flat paint lying on another copy (thinner than 1 cm: baked, it and the ground under it come out black;
  `khy::flatDressing`). Those keep live light. The tip under Bake counts what was left out;
- `places` (one per copy, same order) keeps each copy's key, model file (from the game's folder when it is inside it)
  and where it stood (`khy/LightmapPlaces.h`). A record without them (baked before) still loads when every copy
  stands. A copy whose id is not in the game is looked for by its key too: the ids come from the project's id
  (`.khy/project.json`), and a build without it has another one.

Beside them the bake keeps its atlas as `lightmaps/<name>.layout` (binary, `khy::writeLightmapLayout`): the game draws
with it at once, and a missing copy needs no mesh. Without it (or when a model changed and no longer fits) every copy is
unwrapped again, which took about 40 s, the game frozen, on a level of 519 copies. The log line says which way it went
("the bake's layout" or "unwrapped again"). The game's build copies `lightmaps/*.png`, `*.lightmap.json` and `*.layout`
and `.khy/project.json` next to its scripts (`khy_add_game`), and the APK packer adds names aapt2 would leave out
(a dot-name, a folder starting with `_`) itself.

When that scene opens (in the editor or the game, by `startScene`, File > Open Scene or `scene.switch`), the script
module reads the folder's records for it and, once every named copy stands (scripts may spawn them over the first
seconds; it waits up to 30 s), draws them with the picture (`ModelModule::bakeLightmaps` with `reuse`: the same
copies, order and options give the same unwrap). No script is needed. At the first look the log says how many copies
are not there yet. A copy that is still gone after that (deleted, or a script that now spawns differently) is laid
out again from its model and its kept place, so every copy that is there keeps its own spot in the picture and is
drawn with it; the log names the missing ones by key and model. The ground where a missing copy stood stays dark
(its shadow is in the picture) until the level is baked again. A record from before `places` draws none of its
copies then, with a warning to bake again; a damaged record is an error in Problems. Leaving the scene puts its copies back on live light.

**Clear lightmap** takes the copies drawn with that name back to live light and sets its record aside as
`<name>.lightmap.json.cleared` (rename it back to use it again). The picture and the record are files of the game's
folder, like its scenes: keep them with the game.

## Not yet (the steps after)

- The editor's Bake for code-built meshes (the tennis park bakes itself, `KHY_TENNIS_LIGHTMAP`).
- Still casters out of the shadow map (far cascades first), if the A/B shows the frame time needs it.
- The proof: an A/B on the tennis park on the PC (frame time against 16.7 ms, and stills side by side), and a look
  by eye.
- The GL tier draws the mask too (same shaders); not checked there yet.

## Cost

Rays scale with texels: the defaults (8 texels a metre, 64 sky rays) are about 70 rays a texel. A 50 x 50 m park
with its stands is roughly 5 000 m² of surface, about 320 000 texels, about 22 million rays; tinybvh on 8 cores
should do that in seconds (an estimate, not measured: the PC measures it with the A/B). Lower
`texelsPerMeter` or `skyRays` for a quick look.
