# RENDERING_PRINCIPLES.md — a stable, sharp image, earned per frame

This is the rendering doctrine for Khymera, written after reviewing the
criticisms of modern real-time rendering made by the YouTube channel
[Threat Interactive](https://www.youtube.com/@threatinteractive)
(2026-09-26). The channel is harsh in tone; this file ignores the tone and
the personal attacks and keeps only the technical claims, weighed against
what this engine actually does today.

It sits next to [OPTIMIZATION.md](OPTIMIZATION.md) (performance doctrine,
measured log, backlog). Anything here that ships gets a row in that log.

## The one hard rule: no dithering

**Khymera never uses dithering to render anything.** Not ordered/Bayer or
blue-noise dither, not screen-door or stochastic transparency, not
checkerboard or interleaved rendering, not any effect whose raw output is
a noisy pattern that only looks right after a temporal filter or a blur.
This is the project owner's decision (Kees, 2026-09-26): it makes a game
look bad, and no performance gain changes that. It is also in
[docs/AI_GUIDE.md](AI_GUIDE.md) as a non-negotiable rule.

What to use instead, by problem:

| Problem that dithering is usually used for | Khymera's answer |
|---|---|
| Foliage, fences, hair cards (cutout alpha) | Alpha test + coverage-preserving mips (done, below); MSAA on the edges when MSAA lands |
| See-through objects, fades, LOD cross-fades | Real alpha blending, sorted; or a short opacity fade with blending, not a screen-door pattern |
| Banding in dark gradients (sky, fog) | More precision: an HDR scene target and a 10-bit swapchain where the device has one (both done, ENG-G17) |
| Soft shadow edges | Filtered shadow lookups (PCF, hardware compare), not random taps |
| Cheap volumetrics / AO / reflections | Lower resolution with an edge-aware (bilateral) upsample, or fewer, stable samples; never noise left for TAA |

One caveat to know about: MSAA **alpha-to-coverage** is implemented by
some drivers with a dithered per-pixel sample mask. If we ever use it, it
must be verified on the target drivers to produce no pattern; otherwise we
stay with alpha test.

## How this review was done (and its limits)

- All 33 videos on the channel were listed (titles, lengths).
- Transcripts could **not** be downloaded: YouTube currently answers this
  cloud server with "sign in to confirm you're not a bot" (HTTP 429 /
  `LOGIN_REQUIRED` on every client yt-dlp offers), and the public mirrors
  that proxy captions are blocked the same way. A retry is scheduled; if
  it succeeds this file will be revised.
- What *was* read: each video's full description from the channel feed,
  which for the technical videos includes the **chapter list** and the
  **papers and talks they cite** (SIGGRAPH/GDC material from Crytek,
  Frostbite, Guerrilla, Polyphony, Activision, Valve, AMD). Their argument
  is largely "do what these papers did", so the cited sources were used to
  pin down what each claim means technically. Where the channel's own
  public posts were findable (e.g. their clarification about Nanite and
  quad overdraw), they were used too.
- So the summaries below are the technical positions as they come across
  from chapter structure, cited sources and public statements, **in our
  own words**, not quotes. Treat nuance inside a single video as possibly
  missed.

Videos weighted most (technical, with chapters or sources): 33 *Tutorial:
How to optimize almost every step in modern game rendering*, 28/29
(Crysis 3's deferred MSAA), 26/27 (Fox Engine / MGSV), 25 (textures and
GPU utilisation), 24 (Dead Space menu), 21/22 (The Callisto Protocol
frame breakdown), 32 (vendor-agnostic ray tracing), 19 (top 10 neglected
areas), and the TAA / Nanite / "fake optimization" videos.

## Where Khymera stands today (the baseline)

Read from the code on 2026-09-26:

- **Forward renderer**: one scene pass, lit in the fragment shader
  (`engine/shaders/pbr_common.glsl`: GGX, up to 16 lights, flat ambient, shadow on
  light 0). No G-buffer.
- **No anti-aliasing of any kind**: every attachment is
  `VK_SAMPLE_COUNT_1_BIT`, no post AA, nothing temporal.
- **Output straight to an 8-bit sRGB swapchain**, with Reinhard tone
  mapping per channel inside every surface shader. No HDR intermediate.
- **One 2D shadow map**, manual 3x3 PCF (9 single taps), fixed bias.
- **Textures**: RGBA8 uncompressed, CPU-built mips in linear light,
  trilinear; until today no anisotropic filtering.
- **Culling / batching**: frustum culling and instancing done
  (OPTIMIZATION.md #23, #25); no LODs, no depth prepass, no draw sorting.
- **Render scale** 0.5-1.0 as an opt-in min-spec knob (bilinear, in the tone-map pass since ENG-G17),
  default 1.0 (OPTIMIZATION.md #26).
- **Nothing temporal and nothing dithered anywhere.** That is a strong
  starting point for everything below: we don't have to unwind a TAA
  dependency, we just must not grow one.

## The criticisms, one by one

Each entry: what they argue (our words) → is it right → what it means here.

### 1. Temporal AA and upscalers used as a crutch

**Argument.** Modern pipelines render many effects deliberately
under-sampled (half resolution, checkerboard, a few noisy rays per pixel,
dithered transparency) and rely on TAA / TSR / DLSS to accumulate over
frames and hide it. The result is a soft image, ghosting and smearing in
motion, and effects that fall apart when the camera moves. Then upscaling
is sold as "optimization" when it's really a lower resolution.

**Weighing.** The artifacts are real and well documented (Epic's own TAA
talk, which they cite, describes the history-rejection trade-offs). The
counterpoint is also real: TAA was adopted because it cheaply fixes
specular and sub-pixel aliasing that deferred renderers can't fix with
MSAA, and a well-tuned TAA looks better than no AA. Where they are most
clearly right is the *dependency*: once effects are authored to be noisy,
TAA becomes mandatory and can't be turned off.

**For Khymera.** Adopt the principle: **every frame must be correct on its
own.** No effect may need temporal accumulation to look right. If a
temporal filter is ever added, it's an optional setting on top of an
already clean image, never something an effect depends on. Our render
scale stays an opt-in min-spec knob, never a budget assumption for
content.

### 2. Non-temporal anti-aliasing: MSAA, SMAA, specular AA

**Argument.** (Videos 28, 29, 33 "AA non-temporal aspect".) MSAA was
dropped because of deferred shading's memory and bandwidth cost, but
Crysis 3 shipped MSAA in a deferred renderer in 2013, and the real cost
drivers (per-sample shading everywhere, full-size MSAA G-buffers) can be
contained: detect edge pixels, shade per-sample only there, and add a
morphological filter (SMAA) for what MSAA misses. Also: aliasing on
shiny surfaces should be treated at the material (specular AA), not
blurred away afterwards.

**Weighing.** Technically sound; Crytek's, Valve's and Jimenez's papers
back every piece. The honest limits: MSAA does nothing for shader
aliasing (specular highlights, alpha-tested textures) by itself, and it
costs memory and bandwidth, which matters on our min-spec (software
rasteriser). So it must be a setting, not a requirement.

**For Khymera.** This is the biggest easy win, because **we are forward**:
MSAA in a forward renderer needs no G-buffer tricks at all.

- Specular AA — **done today** (below).
- Coverage-preserving alpha mips — **done today** (below).
- MSAA 2x/4x as a setting, off on min-spec, plus SMAA 1x as a spatial
  post filter: **done** (ENG-F05, below), on by default.
  [#36](https://github.com/Khyretos/khymera-engine/issues/36).

### 3. Overdraw, quad utilisation, LODs and Nanite

**Argument.** GPUs shade pixels in 2x2 quads; triangles that cover only
a few pixels waste most of the lanes, so dense meshes cost far more than
their pixel count. Classic LODs keep triangles large on screen. Nanite
avoids quad waste with its own rasteriser but carries a large fixed cost,
and in typical scenes well-authored LODs are faster. (Their later
clarification: they never claimed Nanite itself uses quads; the point is
that a frame of well-sized triangles beats it.)

**Weighing.** The quad-efficiency facts are standard GPU behaviour. The
Nanite comparison depends heavily on content density; for kitbash-heavy
film-quality scenes Nanite wins. For Khymera's content (Synty low-poly packs,
play-to-make levels) classic LODs are clearly the right tool.

**For Khymera.** LOD selection by screen size, using the LODs Synty packs
already ship, belongs to world streaming/LOD work
([#23](https://github.com/Khyretos/khymera-engine/issues/23)); a
triangle-density / quad-overdraw debug view goes with the draw-order work
in [#37](https://github.com/Khyretos/khymera-engine/issues/37).

### 4. Pass order, prepass, sorting and resource clears

**Argument.** (Video 33 chapters: resource clearing, "how to properly
prepass content", "how to properly sort basepass content"; video 22's
pipeline breakdown.) Many frames waste time on clears nothing needed,
prepasses that include geometry that never occludes anything, and base
passes drawn in an order that defeats early-Z.

**Weighing.** Correct and uncontroversial; it's the kind of thing only a
GPU capture shows. The payoff depends on overdraw, which we haven't
measured.

**For Khymera.** Sort opaque draws front to back (by instance batch), try a
depth prepass for large occluders only and keep it if it measures
faster, and add an overdraw view to see it:
[#37](https://github.com/Khyretos/khymera-engine/issues/37). Our depth
attachments already use `STORE_OP_DONT_CARE`; the colour clear is kept
because it's the cheapest way to start a tile on tiled GPUs.

### 5. Shadows: optimized shadow maps beat ray-traced shadows

**Argument.** (Videos 21, 22, 33 "perspective shadow maps".) Ray-traced
shadows were chosen where well-optimized shadow maps would have looked as
good for a fraction of the cost. Shadow maps are fast when their
resolution is spent where the camera looks (perspective / cascaded
projections), when static casters are cached, and when softening is done
by filtering rather than noise.

**Weighing.** Agreed for our scale. RT shadows win for area-light
softness and huge draw distances, which isn't where we are.

**For Khymera.** Our single shadow map is fine for small scenes; improve it
in this order: hardware depth-compare sampler (bilinear PCF for free),
slope-scaled bias, texel-snapped light projection (no shimmer when the
camera moves), then cascades as already planned in #20:
[#38](https://github.com/Khyretos/khymera-engine/issues/38).

**Upscaling (ENG-F14, 2026-10-31).** Below render scale 1 the tone-map
pass brings the scene up FSR 1-style (`engine/shaders/upscale_fsr1.glsl`, written
from AMD's published algorithm): a 12-tap edge-adaptive Lanczos-2 (EASU)
with deringing, then RCAS-style sharpening from the four nearest source
texels, both on the HDR light through a reversible tone map so bright
pixels don't ring. One pass, no extra image; nothing temporal (§7). The
setting `upscaler` is `fsr1` (default) or `bilinear`, `upscaleSharpness`
0 (most) to 2 (none), 0.2 by default; `KHY_UPSCALER` overrides.

**Dynamic resolution (task 148b, 2026-11-25).** `khy::DynamicResolution` keeps a frame inside its time budget by changing
the render scale while the game runs. Each 30 frames it takes the 90th percentile of the GPU frame time (the slow
frames are the ones that miss a refresh); slower than 93% of the budget, the scale falls to where that slow end
would be at 82% (cost follows the pixel count, so scale times the square root of the ratio, at most 0.15 a step);
faster than 70%, it rises 0.05, but only if the guess for the larger picture stays under 86%. The floor is 0.6, the
ceiling the player's render scale. The budget is the frame limit, or the refresh interval of the window's monitor
with vsync on; with neither (uncapped runs, the benchmarks) it does nothing, so measurements stay true. Off by default:
the setting "Keep the frame rate" (`performance.dynamicResolution`, takes effect on restart), `KHY_DYNRES=1` (0 forces
off) or `Application::setDynamicResolution` (the crowd demo asks for it). The picture below 1 uses the upscaler
(`graphics.upscaler`). Why: the night town at 1080p, MSAA 4x, was GPU bound (Models.render 13.8 ms of 15), p95 34 ms at
vsync; MSAA 2x gave 11.7 ms and 1x 8.9 ms.

**FSR 2 (ENG-F14, 2026-10-31).** `upscaler = "fsr2"` uses AMD's FSR 2.2
(MIT, vendored in third_party/fidelityfx-fsr2):
a temporal upscaler that builds the full-size picture from several jittered
frames, so it is sharper and steadier than FSR 1 at render scale 0.5-0.67.
The camera is jittered in FSR 2's pattern (it replaces TAA), motion vectors
come from the depth and the two cameras (engine/shaders/motion_vectors.comp), and
the result goes into the tone map at display size. It falls back to FSR 1
with MSAA, split screen, a build without it (`KHY_ENABLE_FSR2=OFF`, no
Python 3 or glslang) or a device where it fails to start. AMD builds FSR 2's
shaders with a Windows-only tool; `tools/fsr2/gen_permutations.py` does it
with glslang. Models draw their own motion into the motion vectors (ModelModule:
where they were last frame, and skinned characters' last-frame vertices),
so a character the camera follows stays sharp. That pass is depth-tested
against the scene's depth, so its position must be the scene's own sum
(`viewProj * (model * position)`, `invariant gl_Position` in both model.vert
and motion_objects.vert): computed another way it failed the test on a share
of the pixels and FSR tore a walking character into fragments (G675).
Shared-pose crowd copies still get only their rigid motion. Known limits: instanced
copies (scattered props) and swaying foliage only have the camera's
motion; depth of field and motion blur are skipped while FSR 2 runs.
`"auto"` (the default) picks FSR 3.1, then FSR 2, then FSR 1, the newest
that runs here; `"fsr3"`, `"fsr2"`, `"fsr1"` and `"bilinear"` ask for one.

**FSR 3.1 (ENG-F14, 2026-10-31).** `upscaler = "fsr3"` uses the upscaler
from AMD's FSR SDK 2.4.0 (FSR 3.1.6; MIT, vendored in third_party/fidelityfx-fsr3:
the upscaler and the SDK's Vulkan backend; until 2026-11-12 SDK 1.1.4). Same
inputs, jitter and motion vectors as FSR 2 (Fsr2Pass makes them and hands
them to engine/src/Fsr3Upscaler.cpp), a newer algorithm: less ghosting on
thin and moving things (the Look Check clip shows the running character's
arm). Its shaders are built by `tools/fsr3/gen_permutations.py`. It needs
`shaderStorageImageWriteWithoutFormat` (VulkanDevice turns it on where the
GPU has it); where it can't start it falls back to FSR 2. FSR 2 and the SDK
ship Vulkan helpers with the same names, so khy's FSR 3.1 build renames its
copies (third_party/fidelityfx-fsr3/khy_names.h). The small fixes to AMD's
files for Linux and for drivers without a hidden VRAM heap are marked
`khy:` (KHY_VENDORED.md). Since SDK 2.x AMD publishes these shaders as HLSL
only, so the GLSL side (third_party/fidelityfx-fsr3/sdk/glsl) is khy's to keep
in step; KHY_VENDORED.md says how. FSR 4, the SDK's newest upscaler, comes
only as a signed Windows DLL for DirectX 12: khy cannot use it. Frame generation, FSR 3's other half, is below.

**Frame generation (ENG-F14, 2026-11-01).** While FSR 3.1 upscales (render
scale below 1, no MSAA), the setting `frameGeneration` (or
`KHY_FRAME_GENERATION=1`) also makes a picture halfway between the last
frame and this one and shows it first, so twice the pictures reach the
screen for one rendered frame. AMD's frame interpolation and optical flow
(FSR SDK 2.4.0, the same tag as the upscaler) run on the finished,
tone-mapped picture without the HUD and on the upscaler's own dilated depth,
dilated motion and reconstructed previous depth (engine/src/Fsr3FrameGen.cpp).
AMD's frame generation swapchain is Win32-only, so khy presents the
generated picture itself (engine/src/RendererFrameGen.cpp): the frame is
tone-mapped into an image of its own and the HUD into another (the headset
path's images), both pictures get the HUD in a swapchain image each (so the
HUD stays sharp and never smears), one submit signals both, and the
generated one is presented first. With vsync each present takes its own
refresh, so the two are evenly spaced at the display's rate; without vsync
they arrive close together (a present thread would space them, as AMD's
swapchain does). Needs three swapchain images and
`shaderStorageImageReadWithoutFormat`; not with a headset.
`KHY_FRAME_GENERATION_VIEW=generated` (developer builds) shows the generated
picture in place of the real one, for screenshots. RX 9070 XT, showcase at
render scale 0.75, uncapped, window pinned with KHY_WINDOW=1280x720
(702x782 rendered): 215 rendered frames a second without it, 182 rendered
plus 182 generated (364 shown) with it; interpolation and optical flow cost
about 0.7 ms of GPU there (about 1.7 ms in a larger window). A fast camera swing: the generated
picture differs from each neighbouring real frame by about 2.9 on average
(0-255) against 4.8 between the two real frames, i.e. it lies between them.
Three fixes to AMD's files are marked `khy:` (a descriptor pool that left
out storage buffers, the contexts' size on Linux, a never-bound read).

FSR 4 is not FOSS-compatible yet (closed, DirectX 12 only): revisit
when AMD releases it under an open licence and for Vulkan.

**Light probes (ENG-F15, 2026-10-31).** The "probe-based ambient" above:
`probes.bake{min, max, spacing}` (Lua) or `Application::bakeLightProbes`
lays a box of probes (at most 32^3) and, a few milliseconds a frame,
traces 256 fixed directions from each through the static collision of the
physics world (khy/LightProbes.h). A ray that escapes brings the sky's
light, one that hits brings the sun on that surface (with a shadow ray)
times its albedo; each further bounce adds the light the previous one's
probes found there. Each probe keeps first-order spherical harmonics in
the sky's convention, uploaded as three RGBA16F 3D images (red, green,
blue); lit shaders (PBR, hair, cloth, toon, anime) blend the eight nearest
probes in hardware and use them in place of the sky's ambient inside the
box, fading back to the sky over one cell past it, looked up a quarter cell
off the surface so a wall doesn't take its far side's light. Probes that
start inside a solid take their neighbours' light. Stable by construction:
the same directions every bake, nothing noisy, nothing blended over frames;
the old probes stay until a bake finishes. Script-built boxes bounce their
colour (Application::setProbeAlbedoSource); other surfaces reflect
`albedo` (0.45). `probes.save`/`load` keep a bake with a level
(`.kkprobes`). Checked on a room open to the afternoon sun: the sky's blue
leaves the room and the sunlit carpet tints the walls red (the Look Check
clip). Not yet: model-mesh colours (level meshes bounce the default
albedo), lamps in the bake, re-baking by itself when the level changes,
probes for moving things (they read the same box).

**Probes under cloud shadows (the living sky, 2026-11-01).** Each probe
also keeps its sun share: how much of its light came from the sun (or the
moon, the key light at night), on what its rays hit directly and through the
earlier bounces. It goes up as a fourth 3D image (r) and is saved after the
probes in `.kkprobes` (older files load with none). Where a cloud's shadow
falls (`cloudShadowAt`, the same clouds the sky draws), lit shaders take that
share of the probe's light away with the direct sunlight, so a courtyard's
bounce light dims as a cloud passes over and comes back after it.
`probes.show(false)` draws the sky's ambient as if there were no probes,
to compare the two on one scene (`natural_light.lua`).

**Live light probes (ENG-F01, 2026-11-01).** Real-time global illumination
from what is off screen, the screen-space GI's missing half: after a bake
(or a load), `probes.bake{..., live = true}`, `probes.live(true)` or
`Application::setLightProbesLive` keeps the grid relighting itself, a
slice of probes a frame (about 2 ms of one core, `budget`; under the test harness a fixed
count sized to the grid, the grid once in about 30 frames and 4 to 32 probes, on the
same worker and waited for, so pictures repeat and the frame costs what play
costs: task 159). Each probe
traces its rays again through the scene as it is now and moves a step
towards what it finds (`keep` 0.85: 85% of the old light stays, so a
change settles in about 15 sweeps and noise never flickers). The light at
the rays' hits comes from the grid itself, so every sweep adds a bounce,
as DDGI does: a few sweeps reach what a 3-bounce bake gives. The sun, the
lamps and the sky are read every frame; models and static bodies are
gathered again once they have moved and then held still half a second.
The new light is copied to the probe images inside the frame (a staging
buffer per frame in flight, no wait). So the sun going down, a lamp
switched on, a door opened or a wall knocked down light the room in a
second or two, off screen too. Cost: the slice is CPU time; the GPU side is
the same three 3D images. In a game the slice runs on a worker while the frame is drawn; when the next frame needs the world back it stops between two rays (the probe it was on keeps its old light), so a slow probe (long rays over big terrain) never holds a frame. `probes.info()` says `live`, `sweeps`, `probeMs` (the last slice's slowest probe) and `waitMs` (how long the frame last waited for the worker).
Tests: `LightProbes.LiveProbesFollowTheSunAndGatherBounces`,
`RelightingASliceLeavesTheRestAlone`, `AStoppedRelightLeavesTheProbeItWasOnAlone`. Not yet: a grid that follows the
camera (one fixed box), probes traced on the GPU (ray query).

**Probe visibility (ENG-F01, 2026-11-07).** A probe grid's old flaw: a point
just inside a wall blends the probe on the other side of it, so a sunny
yard's light leaks into the dark room next door (and a room's dark into
the yard). As DDGI does (Majercik et al. 2019, "Dynamic Diffuse Global
Illumination with Ray-Traced Irradiance Fields"), each probe now keeps how
far its rays went: an octahedral tile of 8x8 texels (10x10 with its
border), each the mean distance of the rays around that direction and
the mean of its square (weighted cos^50, capped at 1.5 cells). A point
farther from a probe than its rays usually got in that direction is
behind something, so that probe counts less: Chebyshev's bound on the two
moments, cubed, floored at 0.05; a probe facing away from the surface also
counts less (((cos+1)/2)^2 + 0.2), and tiny weights are crushed so no
probe glows through a thin wall. If every probe is cut, the plain blend
comes back (nothing goes black). The distances come free with the rays a
bake or a live sweep already traces; they are measured again only when
the level's geometry changes (a live grid shares them between frames, so
nothing is copied per frame), go up as one more 3D image (RG16F, 400 bytes
a probe: 1.6 MB for a 16^3 grid, 13 MB at the 32^3 most) and are saved after the sun shares in
`.kkprobes` (older files load without, and blend as before). On the GPU:
one more texture fetch per probe per pixel, at the 8 probes the ambient
already reads. Setting: "Keep light out of walls" (`graphics.probeVisibility`,
on by default; `probes.visibility(on)`, `KHY_PROBE_VISIBILITY=0`). Tests:
`LightProbes.VisibilityKeepsTheYardsLightOutOfTheRoom`,
`TheDistancesAreSavedAndOldFilesLoadWithout`.

**Glowing materials (ENG-F01, 2026-11-07).** glTF's emissive colour (times
KHR_materials_emissive_strength) and emissive map are read into
`ModelMaterial::emissive`/`emissiveTexture`; `models.glow(inst, material,
{r,g,b} [, texture | true])` sets one from Lua (Synty FBX packs have none in the
file); `true` for the texture glows through each material's own albedo map,
so a gem keeps its colours and facets instead of turning into one flat
glowing shape (task 133h). The
model shader adds the glow to the lit colour, so bloom makes it shine. A
light probe's ray that hits the front of a glowing triangle takes its glow
as light too (`ProbeScene::emissive`), so a lava floor, a neon sign or a
lit screen lights the room around it through the probes, with bounces;
the back of the triangle gives nothing. Setting: "Light from glowing
things" (`graphics.glowLight`, 0..1, times the game's `probes.glow`); 0
keeps the glow on screen but takes its light off the probes. Not yet: the
hardware/software ray-traced reflections don't see the glow, nor do the
screen-space GI's hits beyond what is on screen (on screen they do: the
glow is in the colour they read). Tests: `LightProbes.AGlowingMeshLightsTheProbesInFrontOfIt`,
`AMeshSceneSeesAMaterialStartGlowing`, `GltfAsset.ReadsTheGlowAndItsMap`.

**Instant bounce (ENG-F01, 2026-11-08).** Live probes trace every ray again
to relight, so a slice a frame is all a frame can afford and a change takes
a second or two to show. For a level whose walls stand still most rays find
the same surfaces every time; only the light on those surfaces changes. So
`probes.live(true, {instant = true})` (or `probes.bake{live = true, instant
= true}`; `khy/ProbeTransfer.h`) traces each probe's rays once more (a slice
a frame, `budget` ms) and keeps what they hit, merged into surface patches
(about 1 m, one per side a wall faces, each with its colour, glow, normal
and up to 4 points), plus, per probe, how its escaping rays see the sky
(4 x 9 numbers: the sky goes in as nine spherical-harmonic coefficients, so
a mood change or a sunset sky is the same sum). From then on, every frame,
for the whole grid:
1. the sun and every lamp light each patch. Their shadows are tested with
   rays only when the light moved: a lamp switched on, dimmed or recoloured
   costs no ray, one carried about tests the patches in its reach again once
   it has gone `lampMoveTolerance` (25 cm) from where they were last tested,
   and in between only weighs its light again at its new place with the
   shadows it last found (task 133g: a torch in a walking hand moves every
   frame; the bench `probes_instant_update_carried_lamp` went from 1.98 ms a
   frame, tracing on every move, to 0.76 ms in the cloud), and
   the sun tests them again once it has turned half a degree, a slice of
   4096 rays a frame (so its shadows sweep along over a few frames);
2. each patch takes the bounce light from the eight probes around it (the
   weights, probe visibility included, worked out once), so every frame adds
   a bounce, as the live sweeps do;
3. each probe adds up its patches' light and its sky, and goes to the GPU.

So a lamp switched on, the sun going down or a mood's sky changing light
the rooms in the next frame, and the bounces build up over the next few.
The idea is real-time radiosity's (Enlighten: Martin & Einarsson, "A Real
Time Radiosity Architecture for Video Games", SIGGRAPH 2010; Lightsprint's
"Fireball", whose SDK is AGPL, so ideas only): precompute how light goes
between the static level's surfaces, relight it with sums. Measured in the
cloud (Xeon, one core; `khy_bench --filter probes`): a two-storey house of 8
rooms, 2000 probes x 256 rays, 8 lamps and the sun: one live sweep of the
grid 603 ms (300 frames at the 2 ms budget), building instant bounce 175 ms
(once, about 90 frames at 2 ms), then every frame 0.77 ms for the whole grid
(4.6% of a 60 fps frame's 16.7 ms), 2.0 ms with one of the lamps moving.
Against a full bake it agrees within 3% per probe for 1, 2 and 3 bounces
(`ProbeTransfer.EachUpdateAddsTheBounceABakeWould`). What it can't see:
geometry that moves after the build. The engine gathers a level again once
it has moved and held still half a second and builds the patches again
meanwhile (the old ones keep relighting), so a door or a knocked-down wall
shows once the rebuild is done; a level that changes all the time is the
live sweeps' job. Setting: "Instant bounce light" (`graphics.instantBounce`,
on by default): off, a game's instant probes fall back to the live slices.
`probes.info()` says `instant`, `instantMs`, `patches` and `build`. Recipe:
`docs/cookbook/recipes/instant_bounce.lua` (`MODE = "live"` to compare).
Tests: `ProbeTransfer.*`. Not yet: the gather on worker threads (it is plain
sums and splits by probe), fewer shadow points for a lamp that keeps moving.

**Light portals (ENG-F17, 2026-10-31).** The live alternative to baking
for interiors: `portal.add{pos, normal, width, height, room}` (Lua) or
`Lighting::portals` marks a window or doorway and the box of the room it
lights (khy/LightPortals.h). Inside the box the sky's ambient comes only
through that room's portals, plus `leak` (15%, standing in for light
bounced about the room) of it; the box counts 10 cm past its faces, so the
room's own walls are in it; each portal is a
rectangle of the sky's radiance seen through it (looking out through its
middle), and a surface gets its exact diffuse share of it, Lambert's
polygon form factor, so the floor in front of a window is lit more than
the wall beside it and a corner away from it is dim. It costs a few
dozen ALU per portal per pixel inside a room, no textures, nothing baked:
it follows the day/night clock and moods as they change, where light
probes (above) hold a moment. Inside a probe box the probes win. Up to 8
portals (UBO). Not yet: shadows inside the room (a portal lights all of
its box), the sun through a portal (the sun has its own shadowed light).

**Small casters skip wide cascades (PF6, 2026-11-23).** In each sun
cascade a model whose world bounds' half diagonal covers less than one
shadow texel (`ShadowMap::kMinCasterTexels`, `KHY_SHADOW_MIN_TEXELS=n`, 0 =
everything casts everywhere) is not drawn there: its shadow would be a speck
smaller than the filter. Pebbles and cups still cast in the near cascades
and drop out of the far ones; a 400 m cascade at 2048 texels skips things
under about 10 cm across. Both the CPU path (`ModelModule::mightBeVisible`)
and the GPU culler (`gpu_cull.comp`, per pass) make the same test. Hair has
a stricter rule of its own: a head of hair is drawn into a cascade only when
it spans 8 texels or more there (`HairRenderer::shadowWorthDrawing`),
because the head's mesh already casts the blob below that (`KHY_SHADOW_MIN_TEXELS=0`
turns this off too). Point lights'
faces are perspective and keep every caster.

**Hair shadow detail (PF6, 2026-12-07).** Where hair does cast, each
cascade draws only what changes the depth map (`HairRenderer::shadowLod`,
docs/HAIR.md): ribbons thinner than a texel as fewer, wider ones with the
same average coverage, hair overlapping more than 4 layers thinned out, and
segments shorter than a texel joined. Setting `hairShadowDetail` (Full,
Balanced, Fast the default: PC n106 cloth_hair 4.68 / 3.24 / 1.43 ms; `KHY_HAIR_SHADOW_LOD=0/1/2`).
cloth_hair's six heads: about 18 M shadow triangles a frame before, under a
third after.

**Cached far cascade (PF8, 2026-11-23).** The setting `shadowCacheFrames`
(1 = off; 2 to 8, 4 the default since the PC A/B (biomes 7.40 -> 4.23 ms of sun shadows, cloth_hair 5.14 -> 4.69 ms); `KHY_SHADOW_CACHE=n`; Settings > "Far shadow
updates") keeps the farthest sun cascade for up to n frames instead of drawing
it again every frame. The far tile covers the most ground with the most
casters, so it is usually the costliest. The shadow pass then loads the atlas,
clears only the nearer tiles and draws those. The cache is dropped when the
light turns, when the far cascade's sphere moves more than 10% of its radius,
on an atlas resize, on a change in view count, or after a frame without a
scene. The nearer cascades are fitted to the kept far cascade, so the splits
don't jump. The cost: far shadows of moving things lag up to n-1 frames.
Vulkan only.

**GPU occlusion (PF7, 2026-11-23).** `KHY_GPU_OCCLUSION=1` (off by default until the PC's numbers are in; `ModelModule::setGpuOcclusion`) culls the GPU-culled copies of the camera pass against a farthest-depth pyramid of what the camera saw last frame, drawn again from this frame's camera before the pass (OPTIMIZATION #75). It is exact, not dithered: the occluders cut the same alpha texels and cull the same faces as the camera pass, and the test is off while levels cross-fade (a fading copy is dithered in the camera pass). A box reaching the near plane is always drawn.

**Contact shadows (ENG-F16, 2026-10-31).** The setting `contactShadows`
(on by default; `KHY_CONTACT_SHADOWS=0/1`; `KHY_CONTACT_STEPS=n` sets the steps and `KHY_CONTACT_HALF=1` marches one checkerboard half of the pixels a frame, for A/B on weak GPUs) adds the small shadows a shadow
map is too coarse for: under a foot, where a crate meets the floor. After
each frame a compute pass (`engine/shaders/contact_shadows.glsl`) marches 35 cm
towards the sun through the frame's depth in 16 steps from every pixel
nearer than 60 m (fading out from 45 m); a surface in front of the march by
less than 12 cm shades it. The next frame's lit shaders read the result
reprojected, as they read the shadow rays, and multiply the sun's shadow by
it, also when the shadow map is off. Any GPU, one view; one full-screen
dispatch (`khy::ContactShadowSettings` holds the numbers;
`khy::contactShadowMarch` is the same march on the CPU, tested).

**Ray-traced shadows (ENG-F07, 2026-10-18).** The setting `shadowRays`
(off by default; `KHY_SHADOW_RAYS`) is `khy` or `classic`, on GPUs with
ray query (and `khy_software` / `classic_software` on any GPU: ENG-F86
below). Khymera keeps the argument above: the shadow maps stay, and a ray
towards the sun is cast only where they don't reach (past 75 m, up to
600 m), through the stand-ins, so a far grandstand or hill shades the land
behind it again instead of everything past 80 m being lit. `classic`
casts a ray from every pixel through the full geometry and uses it instead
of the map: hard shadows everywhere, the textbook ray-traced look, for
comparison. Both are cast after the frame from its depth (one compute
dispatch, sharing the frame's `RayScene` with reflections and refraction)
and read by the next frame's lit shaders, reprojected; where a pixel showed
something else last frame, the shadow map answers. Measured on the RX
9070 XT, the racing demo at 1019 x 1384 with 4x MSAA: 0.716 ms off, 0.98
khy (+0.26, mostly building the ray scene of moving cars every frame),
1.16 classic (+0.44).

**Lamps that fade like real light (task 133c round 2, 2026-11-14).** A
point light's `range` only fades it out near its edge, (1 - (d/range)^4)^2,
so inside that it lights almost evenly: right for a street lamp's pool, but
a torch with a 10 m reach lit a whole dungeon a flat beige (Kees's PC
stills: mean grey 98/255 before the torch was even taken). `Light::inverseSquare`
(Lua `light.point{inverseSquare = true}`) multiplies the fade by
1 / (1 + d^2): full at the flame, a half at 1 m, a tenth at 3 m, 3% at
6 m, like light spreading over a sphere (the 1 m soft core keeps a face
right at the flame from blowing out). It is the same in every place that
lights with a lamp (`khy::lampFalloff` in khy/LightProbes.h: the lit
shaders' `lightFalloff`, the volumetric fog, the light probes' bake and
instant bounce). Off by default, so every scene made before keeps its look.
Task 133f: the clustered many-lights take it too (a many-light record keeps
its 32 bytes: the intensity goes up negative, and the light loop divides by
1 + d^2 then). The window times the inverse square is the shape Karis
describes for Unreal Engine 4 ("Real Shading in Unreal Engine 4", SIGGRAPH
2013 course notes); ours keeps its 1 m soft core instead of a source radius.

**Spot lights (G837 step 1, 2026-12-19).** A lamp that shines in a cone: a
street lamp's pool, a headlamp, a stage light. `Light::spotOuter` above 0
makes a point light a spot round `Light::direction` (straight down by
default): full light within `spotInner` degrees of its axis, nothing past
`spotOuter` (both from the axis, at most 89), and in between the clamped
scale and offset on the cosine, squared, as Frostbite does (Lagarde and de
Rousiers 2014, section 4.7.1). The cone sits on top of the range, the
inverse square and the clip box, and is the same in every place that lights
with a lamp (`khy::spotCone` and `khy::spotShare` in khy/SpotLight.h:
`Light::falloffAt` and so the light probes, the lightmap baker's lamps
(`LightmapLights::Point::cone`), the lit shaders' `lightFalloff`,
the volumetric fog and the ground mist's lamps, the clustered many lights,
and the GL tier's folded key lights). The key lights' cones ride at the end of
the lighting block (`spotCones`, 16 x 16 bytes), so the vertex shaders' shorter
copies of it keep their offsets; a many-light record grows to 80 bytes. A
light that is no spot has the cone (0, 0, 0, 1): the test lets it through
everywhere, so every scene made before keeps its look.
Lua: `light.spot{pos, dir, inner = 25, outer = 35, ...}` (or `light.point`
with `outer`), `light.set(id, {dir, inner, outer})`, `editor.light`. The
Inspector shows Cone (and, once it is above 0, Travels and Full light within)
for a light and for a prefab's light part (which shines down its own -y, so
its Turn aims it); `editor_placed.json` keeps a script spot's cone as
`"spot": {"travels", "inner", "outer"}`, and Move into Scene keeps it in the
scene light's prefab.

**Spot shadows (G837 step 2).** A spot that casts shadows (`shadows = true`,
the Inspector's Casts shadows) uses a lamp shadow slot like a point light (the
first four that ask, `Lighting::pointShadowSlots`) but draws only the faces of
its shadow cube that its cone reaches (`ShadowMap::spotFaces`: the face its axis
falls in, and each other face whose edge comes within the outer angle plus
2 degrees). A street lamp pointing down with a cone under 43 degrees costs one
shadow pass instead of six; the shaders read the same cube as before, so nothing
else changes. The editor's light panel shows the passes the lamps cost a frame
(`Lighting::shadowFacesDrawn`). Phones: the phone and low-end PC profiles turn
shadows off (`graphics.shadows`), and the GL tier draws no lamp shadows, so a
spot there lights without one (its cone stays). A script light's shadows set in the
editor are saved with its cone (`editor_placed.json` `"shadows": {"on", "reach"}`).

**Spot cone in the editor (G837 step 3).** A picked spot shows its cone in the
scene view: its rim (`editor::spotRim`) as far down its axis as it reaches
(`editor::spotHandleLength`: its range, kept between 1 and 8 m; 3 m when it
reaches everywhere), four lines from the lamp to the rim, and a thin inner rim
where its full light ends. Two knobs: the one at the end of the axis aims it
(`editor::spotAimFromGrab`), the one on the rim makes the cone wider or narrower
(`editor::spotOuterFromGrab`). A drag sets the Inspector's own Travels or Cone row,
so a lamp a script placed keeps it with Save, and is one undo step. The Move
handles still move the lamp.

**Street lamps and the shop fronts' dark bands (task 133f, 2026-11-14).**
Broad dark diagonal bands lay across the town's shop fronts at night. They
were not shadows (they stay with every shadow off): with the range fade
alone a street lamp lit its whole 9 m reach almost evenly and stopped, and
the lamps stand 15 m apart and 4.5 m out from the shop fronts, so each lit a
round pool on the wall and between two pools the wall got nothing. Seen at
an angle the dark diamonds between pools read as bands. A wider range alone
made the street one evenly lit sheet (133d). The street lamps now fade with
the square of the distance out to 12 m (intensity 80): along a shop front the
darkest point keeps about a sixth of the light under a lamp, with no edge
(`LivingTown.StreetLampsLeaveNoDarkGapsOnTheShopFronts`), and the pavement
still goes brighter under each lamp. The price: a ground pixel by the street
walks about 3.3 lamps instead of 2 (from above 8.5 instead of 5.8;
`LivingTown.NightCellsListFewLampsAndMissNone` prints them); 14 m would give a
fifth instead of a sixth for 4.4. The crowd demo's "Lamps fade with
distance" (`KHY_TOWN_LAMP_FADE=0`) shows the old pools.

**A ray-traced lamp (task 133c, 2026-11-13).** One point light can have
its shadows traced too: `Light::rayShadows` (Lua `light.point{shadows =
true, rays = true}`), the first such light that casts shadows
(`Lighting::rayShadowLight`). While the shadow rays are on, the same
compute pass casts a second ray per pixel inside the light's range, from
the surface towards the light, stopping `rayShadowNear` (30 cm) short of
it so a torch's own head or a lantern's frame doesn't shade its flame; the
result goes in the shadow-ray image's third channel (now RGBA16F: sun lit,
view depth, lamp lit or -1, sun traced) and the lit shaders use it in
place of the lamp's cube shadow map where it was traced. The ray scene is
the full geometry while such a lamp is on (its shadows are close up), and
the held item isn't a point-shadow caster (`ModelModule::setPointShadowCaster`),
so the hand that carries the torch doesn't blot out its light. Ray query
only: in software mode the lamp keeps its shadow map. The dungeon demo's
torch is the case it was made for (demos/dungeon_demo).
Since G861 the lamp's shadow has a soft edge: the rays go to points spread over the lamp's radius (0.08 m), two a
pixel outside the half-shadow and eight more only inside it, so the edge fades instead of a solid black cut-out.
`KHY_POINT_SHADOW_SOFT=<metres>` sets that radius; `0` gives the old single hard ray, for a before/after.

**Software ray tracing (ENG-F86, 2026-11-01).** The same shadow rays
on a GPU without ray query, or by choice: `shadowRays` also takes
`khy_software` and `classic_software` (and Lua `rays.shadows`), and
`KHY_SOFTWARE_RAYS=1` makes every ray scene software (`=0` never; left out,
software only where there is no ray query and the GPU has buffer device
addresses). The rays are cast by the same compute pass; only "is anything
in the way" changes, from `rayQueryEXT` to a BVH walked in the shader
(engine/shaders/sw_rays.glsl). The trees come from tinybvh (MIT,
third_party/tinybvh): a static mesh gets a compressed 8-wide BVH (CWBVH, 80
bytes a node, triangles stored pre-transformed for a cheap hit test), built
once on the CPU; a skinned or otherwise moving mesh gets a binary BVH whose
boxes a compute shader refits every frame from the vertices, deepest level
first (engine/shaders/sw_refit.comp), so a walking person's shadow follows the
pose. Instead of a TLAS, a 128 x 128 grid in the sun's view (as far as the
shadow rays reach around the camera) lists the instances whose box crosses
each cell; a ray looks only at its own cell's list and at the few
instances big enough to be in every cell (the ground). A point is also
skipped past casters wholly below it. The moon is the sun at night
(DayNight makes it lights[0]), so moonlight casts the same rays. Checked:
the CPU twins of both walks against every triangle (tests/test_software_bvh.cpp,
0 of 7000 rays disagree), and on the GPU `KHY_RAY_SELFTEST=1` checks 4000
points of a scene with a moved skinned sheet against brute force. Not in
software mode yet: reflections and refraction (they stay ray query only,
and are off when the scene is software). Moving meshes' boxes in the grid
are padded by a quarter so a pose that leaves its rest box is still found.
`KHY_SHADOW_RAY_TIMING=1` logs the shadow pass's GPU time every 2 seconds
(timestamp queries; also `rays.info().ms`), to put the modes side by side.
Measured on the RX 9070 XT with docs/cookbook/recipes/rays.lua (shadow
pass only, sun / moon): `khy` 0.039 / 0.039 ms against `khy_software`
0.064 / 0.063; `classic` 0.103 / 0.202 against `classic_software` 0.283 /
0.454. The software rays cost 1.6x (Khymera) to 2.5x (classic) what ray query
does and look the same; even the worst, classic by moonlight, is under 3%
of a 60 fps frame. The low moon costs `classic` more: its rays cross more
of the scene.

**Many lights without a deferred path (ENG-F08, 2026-10-18).** The gap
asked for a deferred path; a deferred renderer pays for many lights with
a G-buffer: no MSAA (section 2), no glass, a fat target read back per
light. Khymera stays forward and clusters instead (Olsson et al. 2012): the
16 key lights (with shadows) are untouched, and the small lights past
them (`Lighting::manyLights`, up to 1024; script lights spill over there
when the key slots are full) go into a storage buffer. A compute pass
lists per cell of the view (24 x 14 cells, 32 slices: the first from the
eye to 4 m, the rest spaced evenly in log depth out to 300 m, as id's Doom
2016) the lights whose reach touches the cell's box and the tile's four
side planes, and each lit pixel walks only its cell's list. Lights out of
view are left out before (one view). Task 133e: with 16 x 9 cells and 24
slices from 0.1 m, a third of the slices covered the first metre, so far
cells were long wedges listing whole streets of lamps; seen from above the
town at night a ground pixel walked about 24 lamps to be lit by one (2.65 ms
on soucouyant for 782 lamps). Now about 6, and 2 along the street
(`LivingTown.NightCellsListFewLampsAndMissNone`). `KHY_CLUSTER_GRID=32x18x32@5`
sets other cells to compare. Task 133f: the default became 24 x 14 x 32 from
4 m (it was 32 x 18 x 32 from 5 m after 133e): on the town at night soucouyant
measured it within 0.1 ms of the best grid tried, with 42 % fewer cells to
list and 5.5 MB of light lists instead of 9.4 MB (lights and decals share
the grid). The light loop also skips a lamp out of reach
or behind the surface before the square root and the BRDF. Measured on the RX 9070 XT, anim_demo at night at
1019 x 1384 with 4x MSAA (`KHY_ANIM_LIGHTS`; `KHY_CLUSTERS=0` walks every
light, which is what forward rendering without clusters costs): no lamps
0.27 ms; 256 lamps 0.52 clustered against 1.16; 1024 lamps 0.75 against
2.70. Hair, cloth and see-through surfaces take the 16 key lights only.
G420 (clustered lamps, `graphics.clusteredLamps`, Settings > Graphics "Clustered lamps", `KHY_CLUSTERED_LAMPS=0/1`; on by
default since 20 Dec: phone 66.3 against 69.4 ms GPU, PC 1.20 against 1.25 ms, picture diff 0.2%; set it off or `KHY_CLUSTERED_LAMPS=0` for the old path): a script's lamps without shadows go to the many lights first and take a key slot only when those are full, so a pixel
walks the lamps its cell lists instead of every key lamp (KD's 16 site lamps at night cost about 8 ms of 65 on the phone in the
key loop, BUILD n112). Same falloff and BRDF; what changes: hair, cloth and see-through surfaces and the ground mist's lamp halos
see only key lights, so those lamps leave them. Vulkan only (the GL tier folds the many lights back into the key slots). Restart.

### 6. Lighting and GI: stable beats noisy

**Argument.** (Video "Dynamic lighting was better nine years ago",
Fox Engine videos, 33 "WIP GI & hybrid reflections", 32.) Games from
~2015 had convincing dynamic lighting from precomputed or probe-based
indirect light and cheap light volumes; today's per-frame traced GI is
noisy, needs denoising and temporal accumulation, and costs far more. Ray
tracing, when used, should run on any vendor's hardware (compute or
standard ray queries), not be tied to one vendor's features.

**Weighing.** The cost/stability argument is right for most games; the
flexibility of fully dynamic GI (destructible or player-built worlds) is
the real reason engines moved on. Our play-to-make worlds change at
runtime, so fully baked lighting is not enough on its own.

**For Khymera.** Prefer probe-based ambient (spherical harmonics or a small
irradiance cubemap, re-baked in the background when the level changes)
over per-frame traced GI. This is already planned in
[#20](https://github.com/Khyretos/khymera-engine/issues/20) (image-based
ambient) and [#21](https://github.com/Khyretos/khymera-engine/issues/21)
(cheap GI); the principle "stable, no noise, no temporal dependency"
applies to both. Any future ray tracing uses Vulkan's vendor-neutral
`VK_KHR_ray_query`/compute, with a raster fallback.

**Screen-space GI (ENG-F01, 2026-10-17).** An optional setting
(`globalIllumination`, off by default; `KHY_GI=1`) for light bounced
between nearby surfaces and shadow in corners and under things, kept to
this rule: a visibility bitmask (Therrien et al. 2023) over 4 fixed
directions and 8 fixed distances per pixel, the same for every pixel and
every frame, so there is no noise to hide and nothing is blended over
frames. It reads the finished frame and is used by the next one (light
arrives one frame late, reprojected; where that frame didn't see a
surface, the sky alone lights it, as without GI): the one temporal
dependency, accepted for it (Kees, 2026-10-17). Half resolution, read
back with depth-aware weights so it never bleeds across edges. Cost on
the RX 9070 XT at 844 x 1384 with 4x MSAA: 0.29 ms (synty_demo, 722 to
611 fps); on lavapipe it halves the frame rate, which is why it is off by
default. `KHY_GI_VIEW=1` shows what it sees: lit surfaces turn grey by how
much sky they see. `KHY_GI=3` (AO-C) runs a noisy few-sample pass
(`KHY_GI_NOISY_SLICES` 2, `KHY_GI_NOISY_STEPS` 4) only while TAA or FSR 2
averages it; without either it falls back to the full clean pass, the
`KHY_GI=1` picture, and the log says which runs ("Screen GI: ...").

**Reflections (ENG-F02, 2026-10-17).** The setting `reflections` (off by
default; `KHY_REFLECTIONS`) is `screen`, `khy` or `classic`. Screen: lit
opaque surfaces write 2 + smoothness in the scene's alpha (translucents,
particles and the sky write 1 or less, so no extra target or G-buffer is
needed); after the scene a half-resolution pass marches each smooth
surface's reflected ray along its line on screen in 48 equal steps, then
four halvings, and keeps the light where it meets something; the next
frame's lit shaders mix it over the prefiltered sky by smoothness, one
frame late like the GI. One ray, fixed steps: nothing noisy, nothing
blended over frames. Cost on the RX 9070 XT at 844 x 1384 with 4x MSAA:
0.10 ms (anim_demo's polished floor, 420 to 407 fps); lavapipe 13.6 to
12.3 fps. `khy` adds rays through simple stand-ins for what is off
screen, within a budget, and `classic` rays through the full geometry
(both on GPUs with VK_KHR_ray_query; screen elsewhere).

**Khymera and classic ray tracing (ENG-F02).** Both trace inline ray queries
(any vendor, lavapipe too) through a `khy::RayScene` that what is drawn
adds itself to each frame: models (ModelModule) and meshes
(DynamicMeshRenderer), skinned parts refitted from their skinned
vertices every frame, so a reflection moves as the character does. An
update may only move corners: a mesh whose triangles change (a wall that
lost a piece) is built again in the same place, one in other buffers
gets a new structure (`khy/RayMeshWork.h`). A hit
is shaded with its interpolated normal and vertex colour under the sky
and the sun. `classic`: every triangle, every smooth pixel traced
directly, the sun's shadow traced too. `khy` (Kees's ask: keep the look,
cut the cost): screen first, rays only for reflections that leave the
screen, through stand-ins with about a tenth of the triangles over the
same vertices (meshoptimizer), within a ray budget per frame, no shadow
ray. Measured on the RX 9070 XT at 844 x 1384 with 4x MSAA: anim_demo's
polished floor 0.26 ms off, 0.34 screen, 0.58 khy, 0.64 classic; the Synty
demo with every surface reflecting (`KHY_REFLECT_ROUGHNESS=1`) 0.33 off,
0.44 screen, 0.68 khy, 0.72 classic; lavapipe there 33.5 fps off, 22.6
khy, 21.8 classic. On this GPU classic is only a little dearer: Khymera's
gains are the budget (a frame never pays more than it allows) and that it
falls back to screen space where there is no ray tracing.

**Refraction (ENG-F02 part 4, 2026-10-18).** With reflections on (one
view; `KHY_REFRACTIONS=0` turns it off for comparisons), see-through
surfaces drawn with `DynamicMeshRenderer::drawTranslucent` bend what is
behind them by their index of refraction (`ior`: water 1.33, glass 1.5).
Before the translucent draws the 3D pass pauses: one compute dispatch
copies the scene drawn so far, with each pixel's distance from the camera
in alpha, and a pass that loads the same colour and depth goes on. The
first translucent pass then reads that copy where the refracted ray
leads, taken as solid for up to a metre behind the surface, times the
transmittance. What a plain grab pass gets wrong: a sample that lands on
something nearer than the glass (in front of it) is not used, so nothing
in front smears into the glass; the straight-through pixel is read
instead. Measured on the RX 9070 XT with 4x MSAA, anim_demo's glass block
(`KHY_ANIM_GLASS=1`): +0.02 to +0.03 ms (905 x 682: 0.209 to 0.237 ms;
1020 x 1384: 0.319 to 0.341 ms); lavapipe at 960 x 540, 39.8 to 38.1 fps.
Translucents seen through other translucents show only the opaque scene
behind both.

With `reflections = khy` or `classic`, refraction traces rays too,
through the same ray scene as reflections, built once a frame while the
3D pass is paused (outside a render pass, as acceleration structures
need). `khy` traces a refracted ray only where the screen could not show
what is behind the surface: the bent spot is off screen or something in
front of the glass covers it. `classic` traces every refracting pixel.
A hit is shaded as reflections' hits are (normal and vertex colour under
the sky and the sun; classic adds the sun's shadow), so classic shows
textured models in their vertex and material colours only. Measured on
the RX 9070 XT, 1288 x 682 with 4x MSAA, anim_demo's glass block: `khy`
0.473 ms without refraction and 0.519 with (+0.05), `classic` 0.503 and
0.795 (+0.29): Khymera refraction costs a sixth of classic's. (Lavapipe was
not measured: the build machine was busy with CI, load 24.)

**Volumetric fog (ENG-F03, 2026-10-18).** The graphics setting
`volumetricFog` (off by default; `KHY_VOLUMETRIC_FOG=1`) lights the height
fog for real: a grid of 128 x 72 cells over the view, in 48 slices spaced
exponentially from 0.5 m to 96 m, is lit after the shadow pass (one
compute dispatch: the fog's thickness there, the sky's light, the sun's
where its shadow map says it reaches, the point lights' halos) and
summed per column from the camera outwards (a second dispatch, Hillaire's
energy-conserving step). Every lit shader and the sky read it through
the same `fogAlong()`; past 96 m the analytic fog takes over, so far
hills are fogged exactly as before. Fully lit, a cell sends exactly what
the analytic fog does (`fogInscatter`): turning it on only darkens fog in
the sun's shadow (light shafts) and adds lamp halos. What the usual
froxel fog (Frostbite, Unreal) does differently: it jitters the cells and
relies on TAA to blend the noise over frames, which ghosts behind moving
things. Ours has no jitter and nothing carried between frames: stable on
its own (section 1). Measured on the RX 9070 XT, the Synty demo in the
misty-morning mood, 1328 x 682 with 4x MSAA: 0.331 ms off, 0.377 on
(+0.05; the grid's cost does not grow with the resolution). On lavapipe it
costs too much for a PC without a GPU, so it stays off there.

<a id="ground-mist"></a>
**Ground mist (2026-11-11; round 2, task 96b, 2026-11-14).** Low mist
that reacts to what happens in it (`mist.*` in Lua, khy/GroundMist.h; the
idea is from Hector VFX's breakdown of the Kokiri Forest fog in the
Ocarina of Time remake). A true 3D fluid would be far too dear, and it
isn't needed: mist hugs the ground, so the simulation is one flat map seen
from above, 128 x 128 cells over a 64 m square that follows the camera in
whole cells. The third dimension comes back when it is drawn: more mist is
both thicker and taller (up to `thickness` metres, two and a half times
that in a bank), so the flat map reads as banks and hollows.

The resting mist is a formula, not a simulation: two sizes of patch
(value noise), drifting with the weather's wind (`windResponse` of its
speed: low mist moves slower than the air above) and slowly rolling (a
domain warp whose phase turns with time, `turbulence`), so it moves even
when nothing touches it and the CPU pays nothing for that. The map only
holds the *change* from that pattern, and only where something happened:
pushes (things moving through it, every frame) and gusts (an axe swing, a
throw, a landing, a blast: `gust(origin, direction, strength, radius,
spread)`, once) move the air, and the air carries the mist. It is a thin
layer, so it behaves like shallow water rather than smoke in a box: where
the air spreads out the layer thins, where it meets it piles into a bank,
and a bank slumps back into the gap under its own weight (its extra height
is its pressure, `slump`). A mover's push grows with its speed (`wake`):
the body's own room, a bow wave and the air it drags, plus two eddies
behind it that turn opposite ways and take turns (a vortex street), so a
run leaves a swirling wake and a slow walk barely stirs it. Stirred air
keeps curling (vorticity confinement, Fedkiw, Stam and Jensen, "Visual
Simulation of Smoke", SIGGRAPH 2001; `swirl`), and a little viscosity
between neighbours keeps the grid's centred differences from growing a
checkerboard. The change grid drifts with the wind too, in whole cells
plus an offset where it is read, so a drifting hole keeps its shape (a
semi-Lagrangian step of a fraction of a cell would blur it away in a
second). Mist that was pushed grows back to the pattern (`refill`).

How heavy it moves is `heaviness` (task 96d; Kees found round 2 "feels more
like water"). Leaning on the shallow-water wave for the roll-back is what
read as a liquid: a quick shove, a bank that runs back. Smoke and fog are
carried by a damped flow instead (Bridson, "Fluid Simulation for Computer
Graphics", 2nd ed. 2015; Stam, "Stable Fluids", SIGGRAPH 1999). At 1 (the
default) a gust's air reaches the mist over 0.3 s instead of in one step,
pushes give it a tenth less speed, the bank's wave force is a quarter, the
bank creeps out a little more between neighbours, the air blurs more (soft
edges), curls and the eddies behind a runner are slower, and a change of
wind is felt over 0.6 s. 0 is round 2 exactly. Measured on one axe swing
(test `HeavyMistGetsGoingSlowerAndHoldsItsBank`): at 0 the air is fastest
(6.7 m/s) in the swing's first step and the thrown bank is half gone after
1.0 s; at 1 it is fastest (3.7 m/s) after 0.32 s, the bank stands 1.9 s,
the air never runs back, and three quarters as much mist is moved. How
thick it looks stays `density` (extinction per metre). Reacting
smoke that an event pushes open and that then flows back is what Valve
showed for Counter-Strike 2's smoke grenades (2023; their smoke is a voxel
volume, this is our own 2D layer). Only the rectangle where something is
off its rest is solved, in fixed 1/60 s steps on one core: the same pushes
and gusts give the same mist on every machine.

Drawing: per pixel, in every lit shader's fog step (lighting_ubo.glsl
`groundMistAlong`, before the fog): the stretch of the view ray inside the
mist's slab (between the lowest ground and the highest top under the map)
in even steps; each step reads the drawn grid once (four cells blended)
and takes the layer's exact average up and down that step (its height
curve has a closed integral), sunlit by one hardware-filtered tap of the
shadow map. The light (fog colour, the sun's glow, the lamps) is the same
along the stretch except for that shadow, so the steps only add up how
much the mist hides and how much of that is sunlit, and the light is
worked out once per pixel after them, only where there was mist. The map
goes up as a 128 KB buffer, one copy per frame in flight; once a frame one
small compute step (`ground_mist_bake.comp`, `khy::GroundMistBake`, GPU zone
"ground mist") works out the drawn mist on a grid twice as fine (25 cm
cells on the default 64 m map, 512 KB: the resting pattern's four noise
reads plus the change, the ground, the fade at the edge) into set 0,
binding 26. Task 96c: before that, every step of every pixel of every lit
draw worked the pattern out again (16 hashes and eight buffer reads a
step; with that, the showcase's own draws took 0.56 ms more GPU with mist
on in the mist walk on the RX 9070 XT, 1280x720). The drawn grid is within 0.06 of the formula anywhere
(`GroundMist.TheDrawnGridKeepsThePatternsDetail`). Fewer steps for rays
that cover little ground was tried and dropped: the mist lies in the
bottom of the slab, so a long step reads it far from where the ray really
passes through it, and seen from above that was 10 times further off than
8 steps (`GroundMist.FewerStepsCostDetail` keeps the measure). Tunable:
`drawSteps` (8) and `drawDetail` (2), Lua `mist.set{steps, detail}`, the
showcase's Mist steps row, and `KHY_MIST_STEPS`, `KHY_MIST_DETAIL` for checks. Round 1 drew the mist in the
volumetric fog grid; its depth slices cut the thin layer, so how much of it
lay in front of the ground jumped where the ground crossed from one slice
to the next: rings round the camera seen from above (Kees saw them even
with 96 slices and an exact per-slice average). Per pixel there are no
slices, so no rings, and no noise or dithering is needed
(`GroundMist.FromAboveTheGroundShowsNoRings` measures both against an
exact integral). Mist to draw still turns the fog grid on, for the misty
air above it, at its normal slice count (`Application::setGroundMistFogGrid`,
the showcase's Mist light shafts row, `KHY_MIST_FOG_GRID=0` or `1`: off
gives the mood's plain fog above the mist and saves the grid's GPU time). The player's "Ground mist"
setting (`graphics.groundMist`, 0..1) scales how thick it is drawn and
never the map a game reads (`mist.at`); `GroundMist::seeThrough` is the
CPU copy of the drawing, for tests.

On hills the mist lies on the ground a game gives it
(`GroundMist::setGround` in C++, `mist.ground(true)` in Lua for a script's
terrain), read once for each cell as it comes into the square. A push only
counts inside the mist: at most the mist's thickness plus the push's
radius above the ground there. A push at a third-person camera, which
floats above the mist, moves nothing; that was the first demo's mistake,
so `GroundMist::pushesLanded()` (Lua: `mist.info().pushes`) says how many
of a frame's pushes reached the mist, and 0 while you push means they are
in the wrong place. khy_demo shows it in a real scene: the pause menu's
Weather row has Mist, with Mist amount, Mist reacts, Mist wind, Mist density
and Mist heaviness rows;
players, thrown things, cars and falling trees push it, and swings,
throws, landings and blasts gust it (games/showcase/src/Weather.cpp). Measured
in the cloud (2026-11-14, the 40 s mist demo, its CPU shared with a
software GPU): the mist's step took 0.46 ms on average and 1.4 ms at
worst; the unit test keeps a step under 4 ms on any CI machine. Not yet: the GL renderer (no storage buffers
there), and mist that pours down slopes.

**Bloom (ENG-F10, 2026-10-18).** The graphics setting `bloom` (on by
default at a 4% share; `KHY_BLOOM=0` or `1` wins; off on the software-GPU
target) follows Call of Duty: Advanced Warfare (Jimenez 2014): no
brightness threshold (everything glows a little, the brightest the most,
as through real glass), six halvings with a 13-tap filter, the first
weighting its five boxes by 1 / (1 + brightness) so one hot pixel can't
flicker into a blob, then the build back up with a 3x3 tent, normalised
so a flat image blooms to itself; the tone map mixes it in. Compute only,
one frame, nothing carried over. Measured on the RX 9070 XT, the Synty
demo at 836 x 1384 with 4x MSAA: 0.336 ms off, 0.384 on (+0.05).

**LUT colour grading (ENG-F10 part 2, 2026-10-18).** A mood's `lut:`
names a `.cube` file (docs/MOODS.md), the format every grading tool
exports. The tone map applies it last, to the display colours, with a
tetrahedral read (each cell of the table cut into six tetrahedra, four
corners per lookup, as colour tools do) instead of the GPU's trilinear
filter, which bends straight lines through the table and tints greys;
the tests check greys stay grey through a contrast table. One 3D texture
and eight texel reads per pixel at most; no measurable cost on the RX
9070 XT.

**Depth of field (ENG-F10 part 3, 2026-10-18).** The graphics setting
`depthOfField` (off by default; `KHY_DOF=0` or `1` wins, `KHY_DOF_FOCUS`
fixes the focus in metres) blurs what is nearer or farther than the focus
by a thin lens's circle of confusion: a 50 mm lens at f/1.4 by default
(the lens that matches a game's wide view leaves almost everything sharp,
as on a real camera), the circle capped at 1.2% of the image height. The
usual method (Call of Duty: Advanced Warfare) needs tiles of the largest
nearby circle and separate near and far layers. Ours is one gather at half
size: every pixel looks out to the largest circle with 32 golden-angle
samples, and a sample counts where its own circle reaches the pixel,
weighed by one over its area. A sample behind the pixel counts only within
the pixel's own circle, so the background never blurs over a sharp thing
in front of it, while a near sample spreads freely over what is behind.
Auto focus averages 64 depths at the middle of the screen in log distance
and follows them over about a sixth of a second, all on the GPU with
nothing read back; a game can fix the focus instead
(`Application::depthOfFieldSettings()`). Measured on the RX 9070 XT, the
Synty demo at 844 x 1384 with 4x MSAA: 0.385 ms off, 0.479 on (+0.094;
48 samples cost +0.125, and 24 left a visible pattern in heavy blur).

**Motion blur (ENG-F10 part 4, 2026-10-18).** The graphics setting
`motionBlur` (off by default; `KHY_MOTION_BLUR=0` or `1` wins) smears the
image along the camera's movement over a 180-degree shutter (half the
frame time), at most 4% of the image width. The usual method (McGuire et
al. 2012, as in most engines) draws a velocity buffer in every shader and
then finds the largest motion per tile. Ours draws nothing extra: each
pixel's motion comes from its depth and last frame's camera, the
reprojection TAA already uses, so every module and shader gets it for
free and the image stays still when the camera is still. Moving things
seen by a still camera are not smeared; that needs a velocity buffer and
waits until a game asks for it. One compute pass gathers 12 samples along
the motion, shifted per pixel and frame by interleaved gradient noise
(noise, not bands), weighed by depth as McGuire does: a sample in front
counts where its own smear reaches the pixel, one behind only within the
pixel's smear, so a sharp thing near the camera keeps its edge. Measured
on the RX 9070 XT, the Synty demo turning at 1.2 rad/s at 1329 x 682 with
4x MSAA: 0.274 ms off, 0.42 on (+0.14); with a still camera every pixel
leaves at its first test and the cost is within the noise.

### 7. Tone mapping, exposure and colour management

**Argument.** (Fox Engine videos, 33 "tone mapping & exposure
mechanics", sources from Polyphony (GT7) and Frostbite.) Much of what
makes an older game look "right" is careful colour handling: HDR
lighting, a tone curve that doesn't shift hues or crush saturation,
proper exposure. Cheap per-channel curves make bright colours go
yellow/white and look fake.

**Weighing.** Right, and it's a quality issue more than a speed one.

**For Khymera.** Our per-channel Reinhard inside each surface shader is the
weakest part of the current look: it desaturates highlights, it's
duplicated in `translucent_light.frag`, it happens before blending (so
blended surfaces mix tone-mapped values), and with an 8-bit target there
is no room for bloom or exposure. Move to an HDR scene target, one tone
map + exposure pass, and a 10-bit swapchain where available (which is
also our no-dither answer to banding):
[#35](https://github.com/Khyretos/khymera-engine/issues/35). Changing the
curve changes the look of every scene, so it lands as its own reviewed
change, not a silent tweak.

**Chosen (Kees, 2026-09-26): AgX by default, ACES and Reinhard on
request.** The curve now lives once, in `engine/shaders/tonemap.glsl`, and every
lit shader calls it (`pbr_common.glsl`, `translucent_light.frag`,
`ocean.frag`, `fluid_composite.frag`). A game picks it on its lighting:

```cpp
app.lighting().toneMapper = khy::ToneMapper::ACES; // AgX (default), ACES, Reinhard
app.lighting().exposure = 1.2f;                    // scene light is multiplied by this first
```

`KHY_TONEMAP=agx|aces|reinhard|none` forces one for every scene, to compare
them. AgX keeps hues as things get bright (a lit orange wall stays
orange instead of going saturated yellow-orange); ACES has more contrast
and saturation; Reinhard is the old look; `None` shows finished display
colours as they are (the logo intro uses it).

**Done (ENG-G17): one tone-map pass on an HDR scene.** The 3D pass draws
scene light into an RGBA16F image (`Renderer::kSceneColorFormat`); lit,
unlit (grid, particles, debug lines) and additive shaders all write
unbounded light and blend in it. The curve, exposure and look then run
once per pixel in `engine/shaders/tonemap_post.frag`, the first draw of the UI
pass: one full-screen triangle that samples the scene image (a linear
sampler does the render-scale upscale, so there is no blit and no LDR
copy), before the UI draws on top. `Renderer::setClearColor` keeps its
meaning: the scene is cleared to the light the curve shows as that sRGB
colour (`khy::sceneClearColor`, an inverse of the CPU mirror
`khy::toneMapCpu`, which thumbnails use too). Compared with the usual
design (a separate tone-map render pass into an LDR image, then the UI
pass) it saves a render pass, an image and its bandwidth, and the curve
no longer runs once per shaded fragment (overdraw).

**Done (ENG-G17): 10-bit output.** The swapchain is A2B10G10R10 or
A2R10G10B10 (sRGB colour space) wherever the surface offers it
(`khy::chooseSurfaceFormat`; `KHY_SWAPCHAIN_8BIT=1` keeps 8-bit). No sRGB
10-bit format exists, so on such a UNORM swapchain the tone-map pass
encodes sRGB itself, and the UI writes sRGB-encoded colour and blends in
that space (`kTargetEncoded` in the RmlUi shaders, raw ImGui colours), as
a browser does; filters and the thumbnail atlas follow. A 30-bit X
display, which offers nothing but A2R10G10B10, used to get the 8-bit
pipeline's linear colour and showed everything far too dark.

### 8. Textures and GPU utilisation

**Argument.** (Video 25.) Texture bandwidth is often the real
bottleneck. Block compression (BC1/BC4/BC5/BC7) cuts memory and
bandwidth 4-8x at little visual cost, and a frame should balance
arithmetic against memory traffic instead of piling on one.

**Weighing.** Correct and standard practice.

**For Khymera.** Anisotropic filtering — **done today**. Compression at asset
cooking (BC7 for colour, BC5 for normals, ASTC on mobile) was already
backlog item 7 in OPTIMIZATION.md; now tracked in
[#39](https://github.com/Khyretos/khymera-engine/issues/39).

### 9. Rendering what nobody can see: menus

**Argument.** (Video 24, Dead Space remake.) The full 3D scene kept
rendering at full cost behind an opaque menu, so the menu itself had bad
frame rates.

**For Khymera.** When a full-screen opaque UI (marketplace, pause menu) is
open, skip the 3D scene (or reuse the last frame) and draw only the UI:
[#40](https://github.com/Khyretos/khymera-engine/issues/40).

### 10. "Fake realism" and post effects

**Argument.** Heavy film grain, chromatic aberration, lens dirt, motion
blur and general blur are used to make images feel "cinematic" but mostly
hide artifacts and make the image harder to read.

**For Khymera.** We have none of these. Rule: they may exist later only as
optional look settings, off by default, and never to hide an artifact.

### 11. Variable-rate shading: shade less where nobody looks (ENG-F06)

**Argument.** Most of a frame's GPU time in a forward renderer is fragment
shading, and much of the picture doesn't need a shader run per pixel: the
edges of the screen while the player looks at the middle, a clear sky, a
plain wall, deep shadow, fog. GPUs since RDNA 2 / Turing / Arc can run the
fragment shader once for 2x2 or 4x4 pixels in chosen tiles while depth,
coverage and edges stay per pixel (VK_KHR_fragment_shading_rate).

**For Khymera.** `khy/ShadingRate.h`, `ShadingRatePass`, `engine/shaders/shading_rate.comp`.
A shading-rate image (one texel per 8x8 pixels on RDNA) is the last attachment
of the 3D pass and of every pass made like it; every graphics pipeline takes
its rate from that image (`pipelinecache::createGraphics`). Before the pass a
compute dispatch fills it:

- **Foveated**: full rate inside a circle round the gaze point of each view
  (split screen and headset eyes each get their own), 2x2 outside it, 4x4 in
  the far corners above strength 0.5. The gaze is the middle unless a game
  (or later an eye tracker) moves it.
- **Adaptive**: last frame's finished picture, per tile: the mean
  brightness step between neighbouring pixels, per axis, after a squeeze of
  the HDR light and a square root (dark steps count more, as the eye sees
  them). Under the threshold that axis shades at 2, far under it at 4. So a
  fence keeps full rate across its posts and goes coarse along them.
- **Both**: per axis the coarser of the two.

It is not a lower render scale and not a dither: every pixel keeps its own
depth and coverage, the coarse tiles are chosen from what is on screen, and
nothing relies on TAA or a blur to hide a pattern (rule 7 of docs/AI_GUIDE.md).
What it can show: shading detail inside a coarse tile is lost (a fine
texture in a "flat" tile, a specular glint at the edge of the screen), and
the adaptive rates are one frame late, so a fast camera can show a coarse
tile on something that just moved in. Strength trades that against speed.

Every knob is adjustable (the visual-effects rule): a game asks with
`shading.rate{mode=, strength=, gaze=}` (off by default); the player's
`graphics.shadingRate` ("game", "off", "foveated", "adaptive", "both") and
`graphics.shadingRateStrength` (0..2, scales the game's) in the Settings menu
win. F1 > Performance shows the share of shading work left and colours the
coarse tiles over the picture (`KHY_VRS_TILES=1` or `shading.rate{tiles=true}`
draws them with the panel hidden, for pictures). `KHY_VRS=0` builds the 3D pass exactly as
before (no attachment); `KHY_VRS_MODE` / `KHY_VRS_STRENGTH` stand in for the
player's setting in benchmarks; `KHY_VRS_STATS=1` logs the shares every 60
frames (demos with no Lua and no panel). Recipe: `docs/cookbook/recipes/shading_rate.lua`.
Where the GPU lacks it (lavapipe, older GPUs, the GL tier) it is simply off.

The analysis must cost less than it saves. The first version ran one
invocation per tile that read its 64 pixels one after another: 0.33 ms at
3420x1384 on the RX 9070 XT, more than the 0.15 ms it took off the 3D pass of
a light scene. Now a workgroup takes a tile and each invocation reads one
pixel (up to 2x2 on 16-pixel tiles); the steps meet in shared memory.
`KHY_VRS_ANALYSIS=serial` keeps the first way to compare (HW-022 step 4).
In light scenes foveated alone is the cheaper choice; adaptive pays where
the fragment shaders are heavy.

Only opaque surfaces take a coarse rate. A pipeline that blends (glass,
smoke, particles, fades, the UI) or tests stencil (the see-through) is built
at 1x1 with both combiners on KEEP, whatever the rate image says
(`rhi::needsFullRate`, G148): one shade spread over a 2x2 or 4x4 block of a
soft edge or a gradient reads as blocks, 8x8 tiles of them on AMD, which a
friend's RDNA PC showed with VRS on. Model shaders that cut out by alpha set
`PipelineConfig::fullRateShading` for the same reason. Lesson:
`performance/vrs-leaves-blended-and-see-through-draws-alone`.

### 12. Normals rebuilt from a depth picture: guard the lone pixel (task 147b)

Screen-space water (`fluid_water.frag`) rebuilds its surface normal from the
blurred depth of neighbouring pixels. Two rules, both in
`engine/shaders/fluid_normal.glsl`:

- **A pixel with no neighbour on the same surface must still get a normal.**
  A lone drop one pixel wide had no neighbour left or right, up or down; the
  old code then crossed a vector with itself and normalised zero, which is
  NaN. NaN shows as a black dot after tone mapping, so a row of stray
  drops along the tank's front lip read as a row of dark dots. With no
  neighbour, that axis now faces the camera, and a zero cross product falls
  back to the view direction.
- **Measure the slope over a wider step where the surface reaches.** One or
  two pixels apart, the small bumps the blur leaves become a normal that
  changes every pixel, and the sun's glint and the sky reflection turn it
  into grain and dark bars. Ten pixels apart (falling back to two at edges)
  removed most of it; the cost is the same handful of texture reads.

Source: the one-sided "nearer neighbour" difference is from van der Laan,
Green & Sainz, *Screen Space Fluid Rendering with Curvature Flow* (I3D 2009).

### Where we don't follow them (or can't yet)

- **Velocity compensation, TAA tuning** (video 33's longest chapters):
  not applicable while we have nothing temporal.
- **Deferred-specific MSAA tricks**: we are forward; we get MSAA the easy
  way.
- **Screen-space subsurface scattering, decals**: no current need.
- **Vendor-agnostic ray tracing (video 32)**: agreed in principle, not on
  our roadmap soon.

## Done in this change (2026-09-26)

All three are spatial and per-frame: no temporal filter, no dithering.

1. **Anisotropic filtering** (`khy::Texture`, `VulkanDevice`): the
   `samplerAnisotropy` feature is enabled where the device has it, and
   material samplers use up to 8x. Floors and walls at glancing angles
   stay sharp instead of dropping to a blurry mip.
2. **Specular anti-aliasing** (`pbr_common.glsl`: `specularAAKernel`,
   `shadeSurfaceAA`): the spread of the normal within a pixel (its screen
   derivatives) is added to GGX roughness (Kaplanyan/Tokuyoshi, with
   Filament's constants), so distant or tightly curved shiny surfaces
   don't sparkle. Shaders that `discard` take the kernel before the
   discard, since derivatives after it are undefined.
3. **Coverage-preserving alpha mips** (`khy::TextureMips`): for any
   texture with transparent texels, each mip's alpha is scaled so the
   0.5 alpha test keeps the same fraction of texels as the full-size
   image (Castaño 2010). Without it, box-filtered alpha drifts below the
   cutoff and foliage thins out and vanishes with distance. Unit-tested
   (`tests/test_texture_mips.cpp`).

**Also:** `Application::setSceneCovered(true)` for full-screen opaque
menus (#40): the shadow pass and every module's `render()` are skipped,
so a menu frame costs a clear plus the UI. `prepass()` still runs (the
marketplace's thumbnails are rendered there) with
`PrepassContext::sceneCovered` set, and scene-only prepass work (fluid
surfaces in the showcase and melt demo) returns early. Checked headless
in the Synty demo: 0 draw calls, UI intact, validation clean.

**Also:** opaque model draws are sorted nearest first
(`khy::frontToBackOrder`), inside instanced draws and across them (#37).
The measured depth prepass and the overdraw view remain open in #37.

**Also:** MSAA (#36). `graphics.msaa` in settings.json (1, 2, 4 or 8;
default 4) is read at startup, because every scene pipeline bakes the
sample count in; `KHY_MSAA=n` overrides it, and software rasterisers
(the min-spec reference) run at 1x. With MSAA the 3D pass renders into a
multisampled offscreen target that the render pass resolves, then the
tone-map pass reads the single-sample image (ENG-G17), and UI draws on
top at full resolution. `khy::Pipeline` takes the
sample count from the render pass it's built for
(`VulkanDevice::renderPassSamples`), so modules need no changes; RmlUi
and ImGui pipelines use `Renderer::overlayRenderPass()`. Thumbnails use
`Renderer::createSceneCompatiblePass`, so they're anti-aliased too.
Checked headless at 4x (Synty demo, sandbox with thumbnails, UI
showcase): smoother edges, validation clean. SMAA 1x is still open (#36).

**SMAA (ENG-F05, 2026-10-18).** The graphics setting `smaa` (on by
default, Kees; `KHY_SMAA=0` or `1` wins) runs three compute steps over the
finished scene before the tone map reads it: edges where the perceived
brightness of two neighbours differs by more than 0.1; along each edge,
the run of edge pixels followed both ways (up to 16) and the shape its
two ends stand for (a step of a slanted line, an L corner, a U notch);
then each pixel mixes in the neighbour across the edge by the share of it
the shape's smooth line gives that side. What we do differently from
SMAA 1x: the area comes straight from the line (`khy::smaaLineArea`), not
from a precomputed area texture, so there is no data file to ship and
the CPU copy (`khy/Smaa.h`) is the tests' reference. Tested against 16 x
16 supersampled coverage: slanted edges come out 40% or more closer to
the true picture than aliased ones, and the image's mean brightness
moves by under 2%. One frame, no history: nothing ghosts. Measured on
the RX 9070 XT, the Synty demo at 836 x 1384 with 4x MSAA: 0.356 ms off,
0.422 on (+0.07; the machine was busy with CI, best runs compared). The
software-GPU target keeps it off until it is measured there.

**TAA, an option (ENG-F05 part 2, 2026-10-18).** Kees wanted both: SMAA by
default and TAA beside it. The graphics setting `taa` (off by default;
`KHY_TAA=1` or `0` wins) follows rule 1 above: nothing needs it, it only
adds on top of the clean image. The projection moves by under a pixel each
frame (Halton 2, 3 over 8 frames); after SMAA, one compute dispatch mixes
the frame into the history of earlier ones (10% new), found through the
depth with last frame's camera and read between pixels by a Catmull-Rom
curve (a bilinear read blurred the floor lines a little more each frame);
the history is clipped to the mean and spread of the colours around the
pixel now (YCoCg), so a moving arm leaves no trail. Honest limits: there
are no motion vectors, so on moving things the history is clipped rather
than followed (a little softer in motion, no ghost), and split screen
draws without it. Measured on the RX 9070 XT, the Synty demo at 1019 x 1384
with 4x MSAA and SMAA: 0.393 ms off, 0.448 on (+0.055).

**Later the same day:** shadow map quality (#38). The shadow map is
sampled with a depth-compare sampler (each of the 9 PCF taps is a
hardware bilinear comparison), casters get slope-scaled depth bias from
`ShadowMap::casterConfig()` so the shader bias shrank from 0.003 to
0.0005, and the 15 m shadow region now follows the camera's target,
snapped to whole shadow texels so edges don't shimmer. Cascades remain
in #20.

## Adopt list (short)

1. No dithering, ever. (rule, done)
2. Every frame correct on its own; nothing depends on temporal
   accumulation. (rule)
3. Specular AA, coverage-preserving alpha mips, anisotropic filtering.
   (done)
4. MSAA as a setting (done) + SMAA 1x (done, ENG-F05, on by default). (#36)
5. AgX tone curve with exposure, selectable per game (done); HDR
   target, one tone map pass and 10-bit output (done, ENG-G17).
6. Front-to-back sorting (done), measured prepass, overdraw view. (#37)
7. Shadow map quality: compare sampler, slope bias, stable projection. (done, #38)
8. Texture compression at asset cooking. (#39)
9. Don't render the 3D scene behind opaque menus. (done, #40)
10. LODs by screen size (#23); probe-based, stable ambient and GI
    (#20, #21).
