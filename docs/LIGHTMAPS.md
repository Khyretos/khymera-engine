# Lightmaps for still levels (task 87)

A lightmap is light baked once onto the surfaces of things that never move: each surface gets a second set of
texture coordinates into one shared picture (the atlas), and each texel of that picture holds the light that
reaches that spot from the sun, the sky and the lamps, shadows included.

It is an **option** for levels or parts of levels that never change: the tennis park, a fixed indoor map, a
showroom. Live light and the light probes stay the default, because most Khymera worlds change while you play
(digging, building, destruction, day and night), and baked surface light is wrong as soon as anything moves.
See [Rendering and looks](RENDERING_PRINCIPLES.md), section 6, for why.

## Step 1: the baker (this change)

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

## Not yet (the steps after)

- Drawing with it: the second UV set stored in the model, the lit shaders reading the lightmap in place of
  live sun shadow and sky ambient for meshes that have one.
- The editor: a Bake button for a level's still things, and the setting that turns it on per level.
- The proof: an A/B on the tennis park on the PC (frame time against 16.7 ms, and stills side by side), and a look by eye.

## Cost

Rays scale with texels: the defaults (8 texels a metre, 64 sky rays) are about 70 rays a texel. A 50 x 50 m park
with its stands is roughly 5 000 m² of surface, about 320 000 texels, about 22 million rays; tinybvh on 8 cores
should do that in seconds (an estimate, not measured: the PC measures it with the A/B). Lower
`texelsPerMeter` or `skyRays` for a quick look.
