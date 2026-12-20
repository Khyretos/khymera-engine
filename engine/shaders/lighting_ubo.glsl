#ifndef KHY_LIGHTING_UBO_GLSL
#define KHY_LIGHTING_UBO_GLSL
// The lighting uniform buffer (set 0, binding 0), shared by every lit
// shader, and the helpers that read it: ambient light from the sky, the
// gradient sky and height fog. Lit shaders write scene light; the tone
// curve, exposure and look run once per pixel afterwards (tonemap_post.frag).
// Mirrors khy::LightingBuffer's LightingUBOData (engine/src/LightingBuffer.cpp)
// byte for byte; khy::Lighting (Application.h) is what fills it in.
// Every field is a vec4 so std140 adds no hidden padding.

#define SHADOW_CASCADES 4 // khy::ShadowMap::kCascades
#define POINT_SHADOW_FACES 24 // khy::ShadowMap::kMaxPointShadows * khy::ShadowMap::kPointFaces
#define MAX_LIGHTS 16 // khy::Lighting::kMaxLights

// KHY_LITE_DEBUG=<bits> (profiling the phone's per-pixel cost; 0 = everything on, as always): each bit leaves one part of the
// lighting out of every lit shader, so one capture per bit shows what that part costs on the device. 1 specular anti-aliasing,
// 2 cloud shadows, 4 contact and ray shadow lookups, 8 decals and weather, 16 the many-lights loop, 32 sky reflection (the
// prefiltered map; the flat ambient stands in), 64 fog, 128 baked probes (the sky's ambient alone), 256 the ground mist (only
// the analytic fog stays), 512 the volumetric fog grid (same). The GL tier has no
// specialization constants: no switch there.
#ifndef KHY_GL_TIER
layout(constant_id = 253) const int kLite = 0;
#else
const int kLite = 0;
#endif

struct GPULight {
    vec4 directionOrPosition; // xyz = direction or position; w = 1.0 if positional (point), 0.0 if directional
    vec4 colorIntensity;      // rgb = color; a = intensity (<=0 means disabled)
    vec4 params;              // x = range in metres (0 = no falloff), y = point-shadow slot (0..3, -1 = none), z = 1: ray-traced shadow (khy::Lighting::rayShadowLight), w = 1: inverse-square falloff (khy::Light::inverseSquare)
};

layout(set = 0, binding = 0) uniform LightingUBO {
    GPULight lights[MAX_LIGHTS];
    vec4 ambient;   // rgb = average ambient colour; a = shadows on (1) / off (0)
    vec4 cameraPos; // rgb = world-space camera position, for specular
    mat4 lightViewProj;
    mat4 viewProj; // see cube.vert's own comment on why this is here
    vec4 skyZenith;  // rgb, a = sky kind (0 none, 1 gradient, 2 image)
    vec4 skyHorizon; // rgb, a = horizon falloff
    vec4 skyGround;  // rgb, a = image yaw (radians)
    vec4 sunDisc;    // rgb = sun colour x disc intensity, a = cos(sun radius)
    vec4 sunGlow;    // rgb = sun colour x glow strength, a = image sky scale
    vec4 fogColor;   // rgb = fog colour (already the sky's when it follows it), a = density (0 = no fog)
    vec4 fogParams;  // x = height falloff, y = fog height, z = max opacity, w = sun scatter
    vec4 ambientSH[9]; // ambient light, order-2 spherical harmonics (khy::SkySH)
    vec4 shadowTiles[SHADOW_CASCADES];        // each cascade's tile of the shadow map: xy = top left, zw = size (0..1)
    vec4 cascadeScaleOffset[SHADOW_CASCADES]; // cascade c's clip xy = lightViewProj's (the far cascade's) xy * .xy + .zw

    mat4 pointShadowViewProj[POINT_SHADOW_FACES]; // index light * 6 + face: that face's view-projection, khy::ShadowMap::pointFaceViewProj
    vec4 pointShadowTiles[POINT_SHADOW_FACES]; // index light * 6 + face: its tile of the point map, xy = top left, zw = size, 0..1
    vec4 envMap; // x = the reflections' top mip (khy::EnvMap levels - 1), 0 = no map: reflect the ambient SH
    mat4 giViewProj; // the camera the screen-space GI images were made with (last frame's)
    vec4 gi;         // x = 1 when they hold a frame's result, yz = their size in pixels, w = KHY_GI_VIEW (1: show the visibility alone)
    mat4 reflViewProj; // the camera the reflection images were made with (last frame's)
    vec4 refl;         // x = 1 when they hold a frame's result, yz = their size, w = the roughest surface they're for
    vec4 behind;       // x = 1 when this frame's behind image is there (refraction), yz = its size in pixels, w = 1 when the image is there at all (also for the heat haze alone, task 203)
    vec4 fogVolume;    // x = 1 when volumetric fog is on (ENG-F03), y = its near distance, z = its far distance, w = its slices
    mat4 shadowRayViewProj; // the camera the shadow rays were cast with (last frame's)
    vec4 shadowRays;        // x = 1 when they hold a frame's result (ENG-F07), yz = their size, w = reprojection slack
    vec4 clusterParams;     // x = how many many-lights (ENG-F08; 0 = none), y = the first slice's end, z = far distance, w = 1: walk them all (no cells)
    vec4 clusterGrid;       // xyz = cells across, down and deep, w = lights a cell lists at most
    vec4 clusterScreen;     // xy = the scene's size in pixels
    vec4 decalParams;       // x = how many decals (ENG-F12; 0 = none), y = the first slice's end, z = far distance of their cells
    vec4 decalScreen;       // xy = the scene's size in pixels (their cells')
    mat4 contactViewProj;   // the camera the contact shadows were marched with (last frame's, ENG-F16)
    vec4 contactShadows;    // x = 1 when they hold a frame's result, yz = their size, w = reprojection slack
    vec4 moon;              // xyz = towards the moon (ENG-F82), w = its brightness (0 = none)
    vec4 night;             // x = stars 0..1, y = their rotation (rad), z = moon phase, w = cos(moon radius), negative: lights[0] is the moon
    vec4 probeMin;          // light probes (ENG-F15): xyz = the first probe, w = 1 when there are probes
    vec4 probeCell;         // xyz = metres between probes, w = how far past the box (in cells) they fade to the sky
    vec4 probeDims;         // xyz = probes on each axis
    vec4 portalInfo;        // light portals (ENG-F17): x = how many, y = the sky's share left inside their rooms
    vec4 portals[40];       // 5 per portal: center + intensity, halfU, halfV, roomMin, roomMax; tint in the w's of halfU/halfV/roomMin
    vec4 weather;           // ENG-F81 (khy::WeatherLook): x = wetness, y = snow cover, z = cloud cover, w = the sky's fog distance (Fog::skyDistance, 0 = infinite)
    vec4 cloudLayer;        // xy = the clouds' drift (m), z = their height above the camera (m), w = volumetric (0 = the flat layer)
    vec4 skyLife;           // a living sky (khy::SkyLife as drawn): x = twinkle, y = star colours, z = Milky Way, w = meteors
    vec4 cloudLife;         // x = cloud shape phase, y = cloud light, z = cloud shadows, w = sky time (s, wraps hourly)
    vec4 cloudWind;         // xy = the wind (m/s, x and z), z = lightning flash 0..1, w = cloud motion
    vec4 cloudImage;        // x = 1: the cloud pass drew this frame's clouds (binding 24), yz = 1 / the scene's size (px), w = history kept (0..1)
    vec4 cloudGlow;         // x = the sunset glow under the clouds (khy::SkyLife::cloudGlow as drawn, 0 = none),
                            // y = water foam, z = wet shores and shallows (khy::Lighting::water, 0..1), w unused
    // Ground mist (khy::GroundMist, groundMistAlong below; mistGrid.w = 0: none).
    vec4 mistGrid;          // the drawn grid (binding 26): xy = its corner (world x, z), z = drawn cells per metre, w = drawn cells per side
    vec4 mistShape;         // x = metres of mist where full, y = extinction per metre there, z = steps along a ray, w = the lamps' glow in it, lit per step (0: once, at the stretch's middle)
    vec4 cutout;            // the see-through circle round the player (camera_cutout.glsl, khy::Lighting::cutouts): xyz = their middle, w = radius m (0 = none)
    vec4 mistSlab;          // x = the lowest ground under the map, y = the highest top the mist can reach (world y), z = a lamp's reach in the per-step mist (m)
    vec4 cutoutView;        // the wide see-through circle (camera_cutout.glsl): x = the share of the screen it clears (0 = none), y = how see-through the rest of the wall in the way is (0 solid .. 1 gone), z = inside it at the middle, w = 0 the old cut, 1 + the rim's amount for the camera fade
    vec4 toon;              // toon light (khy::Lighting::Toon, pbr_common.glsl toonLight): x = bands (0 = off), y = band edge softness, z = kinds (1 terrain, 2 boxes and breakables, 4 models and the rest), w = strength (0 smooth .. 1 banded)
    vec4 spotCones[MAX_LIGHTS]; // G837: each key light's spot cone (khy::Light::spotCone, khy/SpotLight.h): xyz = axis / (cos inner - cos outer), w = -cos outer times the same; (0, 0, 0, 1) = no spot. Last, so the vertex shaders' shorter copies of this block keep their offsets
} lighting;

// 0..1 value noise on a plane (smooth, cheap): the weather's patches and clouds.
float weatherHash(vec2 p) {
    vec3 q = fract(vec3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}
float valueNoise(vec2 p) {
    vec2 i = floor(p), f = fract(p);
    vec2 u = f * f * (3.0 - 2.0 * f);
    return mix(mix(weatherHash(i), weatherHash(i + vec2(1.0, 0.0)), u.x), mix(weatherHash(i + vec2(0.0, 1.0)), weatherHash(i + vec2(1.0, 1.0)), u.x), u.y);
}
// The same in 3D: the third axis is time for clouds that change shape, or a direction for the sky.
float weatherHash3(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}
float valueNoise3(vec3 p) {
    vec3 i = floor(p), f = fract(p);
    vec3 u = f * f * (3.0 - 2.0 * f);
    float a = mix(mix(weatherHash3(i), weatherHash3(i + vec3(1, 0, 0)), u.x), mix(weatherHash3(i + vec3(0, 1, 0)), weatherHash3(i + vec3(1, 1, 0)), u.x), u.y);
    float b = mix(mix(weatherHash3(i + vec3(0, 0, 1)), weatherHash3(i + vec3(1, 0, 1)), u.x), mix(weatherHash3(i + vec3(0, 1, 1)), weatherHash3(i + vec3(1, 1, 1)), u.x), u.y);
    return mix(a, b, u.z);
}

// The sky prefiltered for reflections (khy::EnvMap, khy::LightingBuffer::setEnvironmentMap):
// equirectangular, one mip per roughness level. A black 1x1 while there is none.
layout(set = 0, binding = 1) uniform sampler2D skyReflections;

// Screen-space GI (ENG-F01, khy::ScreenGiPass): last frame's bounce light
// (rgb) and visibility (a) at half resolution, and its view depth. The
// placeholder (0, 0, 0, 1) when off.
// The GL tier (KHY_GL_TIER, docs/plans/rhi.md) has none of the compute-made
// images below: GLES 3.0 / WebGL2 promise only 16 texture units, and the
// passes that make them are Vulkan only. Each lookup answers "off" there.
#ifndef KHY_GL_TIER
layout(set = 0, binding = 2) uniform sampler2D giLight;
layout(set = 0, binding = 3) uniform sampler2D giDepth;

// Reflections (ENG-F02, khy::ReflectionPass): last frame's reflected light
// (a = 1 where the ray met something) at half resolution, and its view depth.
layout(set = 0, binding = 4) uniform sampler2D reflLight;
layout(set = 0, binding = 5) uniform sampler2D reflDepth;

// Refraction (ENG-F02 part 4, khy::BehindPass): this frame's scene drawn
// before the see-through surfaces, with the distance from the camera in
// alpha (0 = sky). translucent_refract.frag reads it, and effect_haze.frag (task 203).
layout(set = 0, binding = 6) uniform sampler2D behindImage;

// Volumetric fog (ENG-F03, khy::VolumetricFogPass): over the view frustum,
// in exponential slices, the light the fog scatters towards the camera up
// to each slice's far edge (rgb) and how much gets through (a).
layout(set = 0, binding = 7) uniform sampler3D fogVolumeImage;

// Ground mist (khy::GroundMist): per drawn cell, the mist there (x: 0..2.5, the resting pattern plus
// the change from it) and the ground's height (y), worked out once a frame by ground_mist_bake.comp.
// Row by row along +x, rows along +z.
layout(std430, set = 0, binding = 26) readonly buffer GroundMistMap { vec2 mistCells[]; };
#endif

// Many lights (ENG-F08, khy::ClusterLightPass): the small lights past the
// 16 key ones, and per cell of the view (khy/ClusteredLights.h) how many
// touch it and which (the cell's run of maxPerCluster entries).
struct ManyLight {
    vec4 positionRange;  // xyz = world position, w = reach (m)
    vec4 colorIntensity; // rgb = colour, a = intensity; negative: times 1 / (1 + d^2) too (khy::Light::inverseSquare)
    // Task 133i (khy::ClusterLightPass::GpuLight): xyz = the middle of the room it stays in, w = its range
    // (the fade's window; positionRange.w can be shorter, to the room's far corner); xyz = half the
    // room's size (x 0: no room, it lights everything in reach), w = the room's turn about +y (radians).
    vec4 clipCentreRange;
    vec4 clipHalfYaw;
    vec4 cone; // G837: a spot's cone (khy::Light::spotCone): (0, 0, 0, 1) for a light that is no spot
};
// Not on the GL tier (KHY_GL_TIER: OpenGL ES 3 / WebGL2 have no storage buffers;
// docs/plans/rhi.md): there the 16 key lights light everything and decals are off.
#ifndef KHY_GL_TIER
layout(std430, set = 0, binding = 9) readonly buffer ManyLights { ManyLight manyLights[]; };
layout(std430, set = 0, binding = 10) readonly buffer ClusterCounts { uint clusterCounts[]; };
layout(std430, set = 0, binding = 11) readonly buffer ClusterIndices { uint clusterIndices[]; };
#endif

// The cell (khy::clusterIndex) of a pixel at view depth viewDepth, for cells
// ending their first slice at `first` metres and their last at `far`; -1 past far.
// The many lights and the decals share the grid (lighting.clusterGrid).
int clusterCellAt(float viewDepth, vec2 fragCoord, vec2 screen, float first, float far) {
    if (viewDepth < 0.0 || viewDepth >= far) return -1;
    uvec3 g = uvec3(lighting.clusterGrid.xyz);
    uint cz = viewDepth < first ? 0u : min(1u + uint(float(g.z - 1u) * log(viewDepth / first) / log(far / first)), g.z - 1u);
    uvec2 cxy = min(uvec2(fragCoord / screen * vec2(g.xy)), g.xy - 1u);
    return int((cz * g.y + cxy.y) * g.x + cxy.x);
}

// Decals (ENG-F12, khy/Decals.h): their records, and per cell of the view the
// ones whose box may touch it (the cells of the many lights, khy::ClusterLightPass).
struct DecalData {
    mat4 worldToDecal; // the box to -1..1 on each axis, z along its normal
    vec4 colorOpacity; // linear tint, opacity
    vec4 params;       // x = texture layer, y = roughness (< 0: keep the surface's)
    vec4 normal;       // xyz
};
#ifndef KHY_GL_TIER
layout(std430, set = 0, binding = 12) readonly buffer Decals { DecalData decals[]; };
layout(std430, set = 0, binding = 13) readonly buffer DecalCounts { uint decalCounts[]; };
layout(std430, set = 0, binding = 14) readonly buffer DecalIndices { uint decalIndices[]; };
#endif
#ifndef KHY_GL_TIER
layout(set = 0, binding = 15) uniform sampler2DArray decalTextures;
#endif

// Ray-traced sun shadows (ENG-F07, khy::ShadowRayPass): last frame's rays,
// r = how lit, g = the view depth they were cast from (0 = not traced).
#ifndef KHY_GL_TIER
layout(set = 0, binding = 8) uniform sampler2D shadowRayImage;
#endif

// khy::shadowRayLookup: last frame's ray for this surface, or -1 when there
// is none (not traced, or the pixel showed something else): then the map answers.
float shadowRayAt(vec3 worldPos) {
#ifdef KHY_GL_TIER
    return -1.0;
#else
    if ((kLite & 4) != 0) return -1.0;
    if (lighting.shadowRays.x < 0.5) return -1.0;
    vec4 c = lighting.shadowRayViewProj * vec4(worldPos, 1.0);
    vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (c.w <= 0.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThanEqual(uv, vec2(1.0)))) return -1.0;
    vec4 t = texelFetch(shadowRayImage, ivec2(uv * lighting.shadowRays.yz), 0);
    if (t.y <= 0.0 || t.a < 0.5) return -1.0; // a: the sun's ray was cast there
    return abs(t.y - c.w) <= lighting.shadowRays.w * c.w + 0.05 ? t.x : -1.0;
#endif
}

// Last frame's ray towards the ray-shadowed point light (khy::Light::rayShadows, task 133c): how
// lit (0..1), or -1 where it wasn't cast or the pixel showed something else (the map answers).
float pointRayAt(vec3 worldPos) {
#ifdef KHY_GL_TIER
    return -1.0;
#else
    if ((kLite & 4) != 0) return -1.0;
    if (lighting.shadowRays.x < 0.5) return -1.0;
    vec4 c = lighting.shadowRayViewProj * vec4(worldPos, 1.0);
    vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (c.w <= 0.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThanEqual(uv, vec2(1.0)))) return -1.0;
    vec4 t = texelFetch(shadowRayImage, ivec2(uv * lighting.shadowRays.yz), 0);
    if (t.y <= 0.0 || t.z < 0.0) return -1.0; // z: -1 = no ray to the light
    return abs(t.y - c.w) <= lighting.shadowRays.w * c.w + 0.05 ? t.z : -1.0;
#endif
}

// Contact shadows (ENG-F16, khy::ContactShadowPass): r = how lit, g = the
// view depth they were marched from (0 = not marched).
#ifndef KHY_GL_TIER
layout(set = 0, binding = 16) uniform sampler2D contactShadowImage;
#endif

// Last frame's contact shadow for this surface: how lit (0..1), 1 where
// there is none (off, not marched, or the pixel showed something else).
float contactShadowAt(vec3 worldPos) {
#ifdef KHY_GL_TIER
    return 1.0;
#else
    if ((kLite & 4) != 0) return 1.0;
    if (lighting.contactShadows.x < 0.5) return 1.0;
    vec4 c = lighting.contactViewProj * vec4(worldPos, 1.0);
    vec2 uv = c.xy / c.w * 0.5 + 0.5;
    if (c.w <= 0.0 || any(lessThan(uv, vec2(0.0))) || any(greaterThanEqual(uv, vec2(1.0)))) return 1.0;
    vec2 t = texelFetch(contactShadowImage, ivec2(uv * lighting.contactShadows.yz), 0).rg;
    if (t.y <= 0.0) return 1.0;
    return abs(t.y - c.w) <= lighting.contactShadows.w * c.w + 0.05 ? t.x : 1.0;
#endif
}

// The four nearest texels of a half-resolution screen image made with camera
// `viewProj`, weighted by bilinear distance and by how close their depth is
// to this surface's; (0, 0, 0, 0) and total 0 where none matches.
#ifndef KHY_GL_TIER
vec4 screenLookup(sampler2D image, sampler2D depthImage, mat4 viewProj, vec2 size, vec3 worldPos, out float total) {
    total = 0.0;
    vec4 clip = viewProj * vec4(worldPos, 1.0);
    if (clip.w <= 0.0) return vec4(0.0);
    vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return vec4(0.0);
    vec2 t = uv * size - 0.5;
    vec2 base = floor(t), f = t - base;
    vec4 sum = vec4(0.0);
    for (int i = 0; i < 4; ++i) {
        vec2 o = vec2(float(i & 1), float(i >> 1));
        vec2 at = (clamp(base + o, vec2(0.0), size - 1.0) + 0.5) / size;
        float d = textureLod(depthImage, at, 0.0).r;
        float w = (o.x > 0.5 ? f.x : 1.0 - f.x) * (o.y > 0.5 ? f.y : 1.0 - f.y);
        w *= d > 0.0 ? max(0.0, 1.0 - abs(d - clip.w) / (0.05 * clip.w)) : 0.0;
        sum += textureLod(image, at, 0.0) * w;
        total += w;
    }
    return total > 1e-3 ? sum / total : vec4(0.0);
}
#endif

// What a surface at worldPos reflects from the scene, and how sure (a, 0..1):
// none (a = 0) where last frame's ray met nothing or didn't see this surface.
vec4 screenReflectionAt(vec3 worldPos) {
#ifdef KHY_GL_TIER
    return vec4(0.0);
#else
    if (lighting.refl.x < 0.5) return vec4(0.0);
    float total;
    vec4 r = screenLookup(reflLight, reflDepth, lighting.reflViewProj, lighting.refl.yz, worldPos, total);
    return total > 1e-3 ? r : vec4(0.0);
#endif
}

// The GI at a world position: rgb = bounce light (as ambientIrradiance gives
// light), a = how much of the sky it sees. Reprojected into last frame's
// image; where that frame didn't see this surface (it was hidden, or off
// screen) there is none: (0, 0, 0, 1), the sky alone, as without GI.
vec4 screenGiAt(vec3 worldPos) {
#ifdef KHY_GL_TIER
    return vec4(0.0, 0.0, 0.0, 1.0);
#else
    if (lighting.gi.x < 0.5) return vec4(0.0, 0.0, 0.0, 1.0);
    vec4 clip = lighting.giViewProj * vec4(worldPos, 1.0);
    if (clip.w <= 0.0) return vec4(0.0, 0.0, 0.0, 1.0);
    vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
    if (any(lessThan(uv, vec2(0.0))) || any(greaterThan(uv, vec2(1.0)))) return vec4(0.0, 0.0, 0.0, 1.0);
    // The four nearest texels, each weighted by how close its depth is to
    // this surface's (none across an edge onto something else).
    vec2 size = lighting.gi.yz;
    vec2 t = uv * size - 0.5;
    vec2 base = floor(t), f = t - base;
    vec4 sum = vec4(0.0);
    float total = 0.0;
    for (int i = 0; i < 4; ++i) {
        vec2 o = vec2(float(i & 1), float(i >> 1));
        vec2 at = (clamp(base + o, vec2(0.0), size - 1.0) + 0.5) / size;
        float d = textureLod(giDepth, at, 0.0).r;
        float w = (o.x > 0.5 ? f.x : 1.0 - f.x) * (o.y > 0.5 ? f.y : 1.0 - f.y);
        w *= d > 0.0 ? max(0.0, 1.0 - abs(d - clip.w) / (0.05 * clip.w)) : 0.0;
        sum += textureLod(giLight, at, 0.0) * w;
        total += w;
    }
    return total > 1e-3 ? sum / total : vec4(0.0, 0.0, 0.0, 1.0);
#endif
}

// Ambient light reaching a surface facing n: khy::SkySH::irradiance.
// Light probes (ENG-F15, khy::LightProbeTextures): one 3D image per colour,
// xyzw = that colour's four coefficients (SkySH's first four), filtered
// linearly between the eight nearest probes.
#ifndef KHY_GL_TIER
layout(set = 0, binding = 17) uniform sampler3D probeRed;
layout(set = 0, binding = 18) uniform sampler3D probeGreen;
layout(set = 0, binding = 19) uniform sampler3D probeBlue;
// r = how much of the probe's light came from the sun or the moon (khy::LightProbeGrid::sunShares):
// that part dims under a cloud's shadow, as the sunlit ground it bounced from does.
layout(set = 0, binding = 23) uniform sampler3D probeSun;
// Probe visibility (ENG-F01, khy::LightProbeGrid::depthMoments): each probe's octahedral tile of
// its rays' mean distance (r) and mean squared distance (g), 10 x 10 texels (8 inside a border),
// probe (x, y, z) at (x * 10, y * 10) of slice z. Read when probeDims.w = 1.
layout(set = 0, binding = 25) uniform sampler3D probeDepth;
#endif

vec3 ambientIrradiance(vec3 n);
float cloudShadowAt(vec3 worldPos);

// Light portals (ENG-F17, khy/LightPortals.h): inside a portal's room the
// sky comes in only through its portals (plus portalInfo.y of it), each a
// rectangle of the sky seen through it, its exact diffuse form factor.
float portalFormFactor(vec3 c, vec3 u, vec3 v, vec3 p, vec3 n) {
    vec3 r0 = normalize(c - u - v - p), r1 = normalize(c + u - v - p), r2 = normalize(c + u + v - p), r3 = normalize(c - u + v - p);
    vec3 phi = vec3(0.0);
    vec3 e;
    e = cross(r0, r1); if (length(e) > 1e-7) phi += normalize(e) * acos(clamp(dot(r0, r1), -1.0, 1.0));
    e = cross(r1, r2); if (length(e) > 1e-7) phi += normalize(e) * acos(clamp(dot(r1, r2), -1.0, 1.0));
    e = cross(r2, r3); if (length(e) > 1e-7) phi += normalize(e) * acos(clamp(dot(r2, r3), -1.0, 1.0));
    e = cross(r3, r0); if (length(e) > 1e-7) phi += normalize(e) * acos(clamp(dot(r3, r0), -1.0, 1.0));
    phi /= 6.28318530718;
    if (dot(phi, c - p) < 0.0) phi = -phi;
    return clamp(dot(phi, n), 0.0, 1.0);
}

vec3 portalAmbient(vec3 p, vec3 n, vec3 sky) {
    int count = int(lighting.portalInfo.x);
    if (count <= 0) return sky;
    vec3 light = vec3(0.0);
    bool inside = false;
    for (int i = 0; i < count; ++i) {
        vec4 cI = lighting.portals[i * 5], u = lighting.portals[i * 5 + 1], v = lighting.portals[i * 5 + 2];
        vec4 lo = lighting.portals[i * 5 + 3], hi = lighting.portals[i * 5 + 4];
        // A little past the box, so the room's own walls (on its faces) are in it, not flickering in and out.
        if (any(lessThan(p, lo.xyz - 0.1)) || any(greaterThan(p, hi.xyz + 0.1))) continue;
        inside = true;
        vec3 normal = normalize(cross(u.xyz, v.xyz)); // into the room (khy::LightingBuffer orders u and v so)
        if (dot(p - cI.xyz, normal) <= 1e-4) continue;
        float f = portalFormFactor(cI.xyz, u.xyz, v.xyz, p, n);
        if (f > 0.0) light += ambientIrradiance(normalize(cI.xyz - p)) * vec3(u.w, v.w, lo.w) * (cI.w * f);
    }
    return inside ? sky * lighting.portalInfo.y + light : sky;
}

#ifndef KHY_GL_TIER
// Probe visibility's octahedral mapping (khy::LightProbeGrid::octEncode): a unit direction to [0,1]^2.
vec2 probeOctEncode(vec3 d) {
    d /= max(abs(d.x) + abs(d.y) + abs(d.z), 1e-20);
    vec2 e = d.xy;
    if (d.z < 0.0) e = (1.0 - abs(d.yx)) * vec2(d.x >= 0.0 ? 1.0 : -1.0, d.y >= 0.0 ? 1.0 : -1.0);
    return e * 0.5 + 0.5;
}

// The eight nearest probes weighed as DDGI does (khy::LightProbeGrid::irradiance with visibility):
// trilinear, times how much each faces the surface, times how likely it sees it (Chebyshev's bound
// on its rays' distances that way), so a probe on a wall's far side gives the surface almost nothing.
// t: the (normal-offset) point in probe units; basis: SH basis of n.
void probeWeighed(vec3 worldPos, vec3 n, vec3 t, vec4 basis, out vec3 probe, out float sunShare) {
    vec3 dims = lighting.probeDims.xyz;
    vec3 tc = clamp(t, vec3(0.0), dims - 1.0);
    ivec3 base = min(ivec3(floor(tc)), max(ivec3(dims) - 2, ivec3(0)));
    vec3 f = clamp(tc - vec3(base), vec3(0.0), vec3(1.0));
    vec3 p = lighting.probeMin.xyz + t * lighting.probeCell.xyz; // the offset point, as the probes see it
    float range = 1.5 * length(lighting.probeCell.xyz);
    vec3 depthSize = vec3(textureSize(probeDepth, 0));
    vec4 r = vec4(0.0), g = vec4(0.0), b = vec4(0.0);
    vec4 plainR = vec4(0.0), plainG = vec4(0.0), plainB = vec4(0.0);
    float share = 0.0, plainShare = 0.0, total = 0.0;
    for (int k = 0; k < 8; ++k) {
        ivec3 o = ivec3(k & 1, (k >> 1) & 1, (k >> 2) & 1);
        ivec3 q = min(base + o, ivec3(dims) - 1);
        vec3 tri3 = mix(1.0 - f, f, vec3(o));
        float tri = tri3.x * tri3.y * tri3.z;
        vec3 probePos = lighting.probeMin.xyz + vec3(q) * lighting.probeCell.xyz;
        vec3 toProbe = probePos - worldPos;
        float facing = (dot(toProbe * inversesqrt(max(dot(toProbe, toProbe), 1e-12)), n) + 1.0) * 0.5;
        float w = facing * facing + 0.2;
        vec3 d = p - probePos;
        float dist = length(d);
        if (dist > 1e-4) {
            vec2 uv = probeOctEncode(d / dist);
            vec3 at = vec3(vec2(q.xy) * 10.0 + 1.0 + uv * 8.0, float(q.z) + 0.5) / depthSize;
            vec2 m = textureLod(probeDepth, at, 0.0).rg;
            float rr = min(dist, range);
            if (rr > m.x) {
                float variance = abs(m.y - m.x * m.x);
                float diff = rr - m.x;
                float c = variance / max(variance + diff * diff, 1e-12);
                w *= max(0.05, c * c * c);
            }
        }
        if (w < 0.2) w *= w * w / 0.04;
        vec4 pr = texelFetch(probeRed, q, 0), pg = texelFetch(probeGreen, q, 0), pb = texelFetch(probeBlue, q, 0);
        float ps = texelFetch(probeSun, q, 0).r;
        plainR += pr * tri; plainG += pg * tri; plainB += pb * tri; plainShare += ps * tri;
        w *= tri;
        r += pr * w; g += pg * w; b += pb * w; share += ps * w;
        total += w;
    }
    if (total > 1e-6) {
        r /= total; g /= total; b /= total; share /= total;
    } else { // every probe hidden: plain trilinear, never black
        r = plainR; g = plainG; b = plainB; share = plainShare;
    }
    probe = max(vec3(dot(r, basis), dot(g, basis), dot(b, basis)), vec3(0.0));
    sunShare = share;
}
#endif

// The diffuse light a surface at worldPos facing n gets from all around,
// over pi: the baked probes inside their box (looked up a little off the
// surface, so a wall's probe on its far side doesn't leak through), the
// sky's ambient outside it, blended over probeCell.w cells at its edge.
// `clouds` is cloudShadowAt(worldPos) when the caller has it already (it
// costs a noise lookup), or < 0 to work it out here if a probe needs it.
vec3 ambientAt(vec3 worldPos, vec3 n, float clouds) {
    vec3 sky = portalAmbient(worldPos, n, ambientIrradiance(n));
#ifdef KHY_GL_TIER
    return sky;
#else
    if (lighting.probeMin.w < 0.5 || (kLite & 128) != 0) return sky;
    vec3 t = (worldPos + n * (0.25 * min(lighting.probeCell.x, min(lighting.probeCell.y, lighting.probeCell.z))) - lighting.probeMin.xyz)
           / lighting.probeCell.xyz;
    vec3 outside = max(max(-t, t - (lighting.probeDims.xyz - 1.0)), vec3(0.0));
    float fade = clamp(1.0 - max(outside.x, max(outside.y, outside.z)) / max(lighting.probeCell.w, 1e-3), 0.0, 1.0);
    if (fade <= 0.0) return sky;
    vec4 basis = vec4(0.282095, 0.488603 * n.y, 0.488603 * n.z, 0.488603 * n.x);
    vec3 probe;
    float sunShare;
    if (lighting.probeDims.w > 0.5) {
        probeWeighed(worldPos, n, t, basis, probe, sunShare);
    } else {
        vec3 uvw = (clamp(t, vec3(0.0), lighting.probeDims.xyz - 1.0) + 0.5) / lighting.probeDims.xyz;
        vec4 r = textureLod(probeRed, uvw, 0.0), g = textureLod(probeGreen, uvw, 0.0), b = textureLod(probeBlue, uvw, 0.0);
        probe = max(vec3(dot(r, basis), dot(g, basis), dot(b, basis)), vec3(0.0));
        sunShare = textureLod(probeSun, uvw, 0.0).r;
    }
    if (sunShare > 0.0) probe *= mix(1.0, clouds >= 0.0 ? clouds : cloudShadowAt(worldPos), clamp(sunShare, 0.0, 1.0));
    return mix(sky, probe, fade);
#endif
}

vec3 ambientAt(vec3 worldPos, vec3 n) { return ambientAt(worldPos, n, -1.0); }

vec3 ambientIrradiance(vec3 n) {
    vec3 r = lighting.ambientSH[0].rgb * 0.282095;
    r += lighting.ambientSH[1].rgb * (0.488603 * n.y) + lighting.ambientSH[2].rgb * (0.488603 * n.z)
       + lighting.ambientSH[3].rgb * (0.488603 * n.x);
    r += lighting.ambientSH[4].rgb * (1.092548 * n.x * n.y) + lighting.ambientSH[5].rgb * (1.092548 * n.y * n.z);
    r += lighting.ambientSH[6].rgb * (0.315392 * (3.0 * n.z * n.z - 1.0));
    r += lighting.ambientSH[7].rgb * (1.092548 * n.x * n.z) + lighting.ambientSH[8].rgb * (0.546274 * (n.x * n.x - n.y * n.y));
    return max(r, vec3(0.0));
}

// What a surface of perceptual roughness `roughness` reflects of the sky
// towards r: the prefiltered map at that roughness's mip (khy::EnvMap level
// i is roughness i / (levels - 1)), or the ambient SH when there is no map.
vec3 skyReflection(vec3 r, float roughness) {
    float top = lighting.envMap.x;
    if (top <= 0.0 || (kLite & 32) != 0) return ambientIrradiance(r);
    vec2 uv = vec2(0.5 + atan(r.x, -r.z) / (2.0 * 3.14159265), acos(clamp(r.y, -1.0, 1.0)) / 3.14159265); // khy::equirectUv
    return textureLod(skyReflections, uv, roughness * top).rgb;
}

// The share of the environment a surface reflects (the split sum's second
// factor), Karis's analytic fit: khy::envBRDFApprox.
vec3 envBRDFApprox(vec3 specularColor, float roughness, float NdotV) {
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NdotV)) * r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04) * a004 + r.zw;
    return specularColor * ab.x + ab.y;
}

int skyKind() { return int(lighting.skyZenith.a + 0.5); }
// G398: kind 3 is the mood's picture with the engine's clouds drawn over it (khy::skyKindForShader, SkyLife::cloudsOverPicture).
bool skyIsPicture() { int k = skyKind(); return k == 2 || k == 3; }
bool skyHasClouds() { int k = skyKind(); return k == 1 || k == 3; }

// How much of light i reaches worldPos: 1 for the sun and for point lights with no range, params.x <= 0; otherwise (1 - (d / range)^4)^2, 1 at the light and 0 at range, as khy::Light::falloffAt.
// params.w = 1: times 1 / (1 + d^2) as well (khy::Light::inverseSquare).
// G837: how much of key light i's cone reaches worldPos: 1 inside the inner cone and for a light that is no spot
// (its cone is (0, 0, 0, 1)), 0 past the outer one, smooth between (khy::spotShare, squared).
float spotShare(int i, vec3 worldPos) {
    vec4 cone = lighting.spotCones[i];
    vec3 away = worldPos - lighting.lights[i].directionOrPosition.xyz;
    float len = length(away);
    if (len <= 1e-6) return 1.0; // at the lamp itself, as khy::Light::falloffAt
    float t = clamp(dot(away / len, cone.xyz) + cone.w, 0.0, 1.0);
    return t * t;
}

float lightFalloff(int i, vec3 worldPos) {
    if (lighting.lights[i].directionOrPosition.w < 0.5) return 1.0;
    float range = lighting.lights[i].params.x;
    float d = length(lighting.lights[i].directionOrPosition.xyz - worldPos);
    float w = spotShare(i, worldPos); // G837: a spot's cone; 1 for a point light
    if (range > 0.0) {
        float t = d / range;
        float f = clamp(1.0 - t * t * t * t, 0.0, 1.0);
        w *= f * f;
    }
    return lighting.lights[i].params.w > 0.5 ? w / (1.0 + d * d) : w;
}

// The gradient part of the sky: khy::gradientSkyRadiance.
vec3 skyGradient(vec3 d) {
    if (d.y >= 0.0) {
        float t = pow(clamp(d.y, 0.0, 1.0), 1.0 / max(lighting.skyHorizon.a, 0.05));
        return mix(lighting.skyHorizon.rgb, lighting.skyZenith.rgb, t);
    }
    float t = 1.0 - pow(1.0 - clamp(-d.y, 0.0, 1.0), 8.0);
    return mix(lighting.skyHorizon.rgb, lighting.skyGround.rgb, t);
}

vec3 sunDirection() { return normalize(-lighting.lights[0].directionOrPosition.xyz); }

// The sunset glow (khy::SkyLife::cloudGlow): with the sun low or just set, its light comes in level
// through the clear air at the horizon and catches the clouds from below: their undersides go warm
// orange, then pink as the sun sinks, brightest towards the sun, while the tops above stay in the
// dusk. `under` 0..1: how much of this spot faces down (1 = a cloud's base). 0 by day, at night
// and with the glow off.
vec3 cloudSunsetGlow(vec3 dir, float under) {
    float amount = lighting.cloudGlow.x;
    if (amount <= 0.0 || lighting.night.w < 0.0) return vec3(0.0);
    vec3 l = sunDirection();
    float low = smoothstep(-0.12, -0.01, l.y) * (1.0 - smoothstep(0.05, 0.22, l.y));
    if (low <= 0.0) return vec3(0.0);
    // Its colour: the sun's own (already warm when it is low), deeper and pinker once it has set.
    vec3 sun = lighting.lights[0].colorIntensity.rgb;
    vec3 hue = sun / max(max(sun.r, max(sun.g, sun.b)), 1e-4);
    vec3 warm = mix(mix(vec3(1.0, 0.45, 0.18), hue, 0.35), vec3(0.95, 0.32, 0.38), smoothstep(0.02, -0.1, l.y));
    // As bright as the sky near the horizon, so it sits in the picture at any exposure.
    float sky = dot(lighting.skyHorizon.rgb, vec3(0.2126, 0.7152, 0.0722));
    vec2 flatDir = dir.xz, flatSun = l.xz;
    float towards = length(flatDir) > 1e-4 && length(flatSun) > 1e-4 ? dot(normalize(flatDir), normalize(flatSun)) : 0.0;
    float side = 0.3 + 0.7 * pow(0.5 + 0.5 * towards, 2.0);
    return warm * (sky * 1.3 * amount * low * side * clamp(under, 0.0, 1.0));
}

// Henyey-Greenstein phase function: the standard single-lobe model of
// light scattered forward by haze (the sun's halo).
float phaseHG(float cosTheta, float g) {
    float g2 = g * g;
    return (1.0 - g2) / (4.0 * 3.14159265 * pow(max(1.0 + g2 - 2.0 * g * cosTheta, 1e-4), 1.5));
}

// The cloud layer (ENG-F81; the living sky). One layer of cumulus `cloudLayer.z`
// metres above the camera and kCloudThickness thick, fixed to the world (walk
// under it and it passes over you), drifting with the wind. Its shapes roll and
// change as cloudLife.x moves on (faster in wind), they stretch along the wind,
// and a storm tears them. sky.frag draws it; lit surfaces take its shadow.
const float kCloudThickness = 900.0;

// The noise the layer is cut from at world (x, z), 0..1: 5 octaves for the sky,
// fewer for light and shadow taps (the same big shapes, less fine detail).
float cloudNoise(vec2 xz, int octaves) {
    vec2 p = (xz + lighting.cloudLayer.xy) / 1100.0;
    float phase = lighting.cloudLife.x;
    // Longer along the wind than across it, more so the harder it blows.
    vec2 w = lighting.cloudWind.xy;
    float ws = length(w);
    if (ws > 0.5) {
        vec2 a = w / ws;
        float along = dot(p, a);
        p += a * along * (1.0 / (1.0 + min(ws, 25.0) * 0.03) - 1.0);
    }
    // Billows: a slow warp of the whole field that rolls on with the phase.
    float warpAmount = 0.55 * clamp(lighting.cloudWind.w, 0.0, 1.0);
    if (warpAmount > 0.0) {
        vec2 q = p * 0.6;
        p += (vec2(valueNoise3(vec3(q, phase * 0.35)), valueNoise3(vec3(q + 5.2, phase * 0.35 + 3.1))) - 0.5) * warpAmount;
    }
    float sum = 0.0, amp = 0.5, norm = 0.0, z = phase;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * valueNoise3(vec3(p, z));
        norm += amp;
        p = p * 2.03 + vec2(17.1, 9.2);
        z = z * 1.7 + 0.37; // small puffs change faster than the big shapes
        amp *= 0.5;
    }
    return sum / norm;
}

// khy::cloudDensity: how much cloud the noise makes at this cover (x, 0..1), and how thick it is there (y).
vec2 cloudCoverOf(float n) {
    float cover = lighting.weather.z;
    float edge = 1.0 - cover * 1.3;
    return vec2(smoothstep(edge, edge + 0.25, n), clamp((n - edge) * 2.0, 0.0, 1.0));
}

// Volumetric clouds (khy::SkyLife::cloudVolume > 0, cloudLayer.w): the same layer as
// a real 3D volume, ray-marched by sky.frag. The density is Andrew Schneider's
// (GPU Pro 7, "Real-time volumetric cloudscapes", Guerrilla's Nubis) as written by
// diharaw/volumetric-clouds (MIT, Dihara Wijetunga; src/shader/clouds_fs.glsl
// sample_cloud_density): low-frequency Perlin-Worley dilated by Worley FBM for the
// heaps, cut back by the coverage, then eroded by high-frequency Worley, wispy at
// the base and billowy on top. khy::CloudNoise makes both textures. Ours: the
// coverage map is a slow slice of the shape noise, the tops lean with the wind,
// the shapes boil upwards as cloudLife.x moves on, storms build tall towers.
// Not on the GL tier (KHY_GL_TIER: two more texture units than GLES 3.0's 16 allow, and
// the noise is made for Vulkan only): there the clouds stay the flat layer.
#ifndef KHY_GL_TIER
layout(set = 0, binding = 21) uniform sampler3D cloudShapeNoise; // read by the fragment shaders and clouds.comp
layout(set = 0, binding = 22) uniform sampler3D cloudDetailNoise;
#endif

// The clouds are the volumetric ones (cloudLayer.w > 0), not the flat layer. A macro, so
// Vulkan's shaders stay as they were.
#ifdef KHY_GL_TIER
#define KHY_CLOUDS_VOLUMETRIC false
#else
#define KHY_CLOUDS_VOLUMETRIC (lighting.cloudLayer.w > 0.0)
#endif

const float kPlanetRadius = 6360000.0;
const float kCloudSigma = 0.035; // extinction per metre at density 1

// From the base to the top: taller in heavy weather (cumulonimbus).
float cloudVolumeThickness() { return mix(1200.0, 3600.0, smoothstep(0.5, 1.0, lighting.weather.z)); }

// Height above the camera's ground, the planet's curve included (so the layer comes down to the horizon).
float cloudAltitude(vec3 p) {
    vec2 d = p.xz - lighting.cameraPos.xz;
    return p.y - lighting.cameraPos.y + dot(d, d) / (2.0 * kPlanetRadius);
}

float cloudRemap(float x, float a, float b, float c, float d) { return c + (x - a) / max(b - a, 1e-5) * (d - c); }

// Where clouds may be at world (x, z), 0..1 (Schneider's weather map): the cover, broken into
// fields and gaps tens of kilometres across.
float cloudCoverageAt(vec2 xz) {
#ifdef KHY_GL_TIER
    return 0.0;
#else
    float cover = lighting.weather.z;
    vec2 p = (xz + lighting.cloudLayer.xy) / 24000.0;
    vec4 n = textureLod(cloudShapeNoise, vec3(p, lighting.cloudLife.x * 0.015), 1.0);
    float m = clamp(((n.r * 0.6 + n.g * 0.4) - 0.5) / 0.4, 0.0, 1.0); // its 5th..95th percentiles to 0..1
    return clamp(cover * 0.85 + cover * cover * 0.15 + (m - 0.5) * 1.2 * (1.0 - cover * cover), 0.0, 1.0);
#endif
}

// Cloud density at world p, h = its height in the layer 0..1; `detail`: erode with the fine noise.
float cloudVolumeDensity(vec3 p, float h, bool detail) {
#ifdef KHY_GL_TIER
    return 0.0;
#else
    if (h <= 0.0 || h >= 1.0) return 0.0;
    float cov = cloudCoverageAt(p.xz);
    if (cov <= 0.0) return 0.0;
    vec2 w = lighting.cloudWind.xy;
    float ws = length(w);
    vec3 q = p;
    q.xz += lighting.cloudLayer.xy;
    if (ws > 0.5) q.xz += w / ws * (h * min(ws, 25.0) * 40.0); // the tops lean downwind
    q.y -= lighting.cloudLife.x * 900.0; // boiling: the shapes rise through the layer as the phase moves on
    vec4 lf = textureLod(cloudShapeNoise, q / 6500.0, 0.0);
    float fbm = lf.g * 0.625 + lf.b * 0.25 + lf.a * 0.125;
    float base = cloudRemap(lf.r, fbm - 1.0, 1.0, 0.0, 1.0);
    base = clamp((base - 0.68) / 0.25, 0.0, 1.0); // khy::CloudNoise's spread (5th..95th percentile) to 0..1
    // Cumulus: a flat base, domed tops (less density higher up, so the coverage cut rounds them).
    float profile = smoothstep(0.0, 0.07, h) * smoothstep(1.0, 0.5, h);
    base = cloudRemap(base * profile, 1.0 - cov, 1.0, 0.0, 1.0) * cov;
    if (base <= 0.0) return 0.0;
    if (detail) {
        vec3 hf = textureLod(cloudDetailNoise, q / 800.0, 0.0).rgb;
        float hfbm = clamp((hf.r * 0.625 + hf.g * 0.25 + hf.b * 0.125 - 0.52) / 0.33, 0.0, 1.0);
        float erode = mix(hfbm, 1.0 - hfbm, clamp(h * 8.0, 0.0, 1.0)); // wisps below, billows above
        base = cloudRemap(base, erode * 0.45 * cov, 1.0, 0.0, 1.0);
    } else {
        base = cloudRemap(base, 0.35 * cov, 1.0, 0.0, 1.0); // the erosion on average, so coarse samples see the same amount of cloud
    }
    return clamp(base, 0.0, 1.0);
#endif
}

// How much cloud the light crosses on its way down to worldPos (optical depth): four
// samples through the layer along l, the big shapes only. The same clouds the sky draws.
float cloudVolumeDepth(vec3 worldPos, vec3 l) {
    float thick = cloudVolumeThickness(), base = lighting.cloudLayer.z;
    float tau = 0.0;
    for (int i = 0; i < 4; ++i) {
        float h = (float(i) + 0.5) / 4.0;
        float y = lighting.cameraPos.y + base + h * thick;
        vec3 p = worldPos + l * (max(y - worldPos.y, 0.0) / l.y);
        tau += cloudVolumeDensity(p, (cloudAltitude(p) - base) / thick, false);
    }
    return tau * (thick / 4.0) / l.y * kCloudSigma;
}

// How much sun (or moon: lights[0]) reaches a surface past the clouds, 0..1.
// Shadows move over the ground as the clouds drift. Weaker under full
// overcast, where the weather has already dimmed the sun itself.
float cloudShadowAt(vec3 worldPos) {
    if ((kLite & 2) != 0) return 1.0;
    float cover = lighting.weather.z, strength = lighting.cloudLife.z;
    if (cover <= 0.0 || strength <= 0.0 || lighting.lights[0].directionOrPosition.w > 0.5) return 1.0;
    vec3 l = sunDirection();
    if (l.y <= 0.02) return 1.0;
    float dark;
    if (KHY_CLOUDS_VOLUMETRIC) {
        // Volumetric: soft (light scatters on through a cloud's thin edge), dark under the heaps.
        dark = (1.0 - exp(-cloudVolumeDepth(worldPos, l) * 0.35)) * (1.0 - 0.6 * cover * cover);
    } else {
        float planeY = lighting.cameraPos.y + lighting.cloudLayer.z + kCloudThickness * 0.4;
        vec2 at = worldPos.xz + l.xz / l.y * max(planeY - worldPos.y, 0.0);
        vec2 c = cloudCoverOf(cloudNoise(at, 4));
        dark = smoothstep(0.0, 0.6, c.x) * (0.6 + 0.3 * c.y) * (1.0 - 0.6 * cover * cover);
    }
    return clamp(1.0 - min(strength, 2.0) * dark * smoothstep(0.02, 0.2, l.y), 0.05, 1.0);
}

// Colour of the air looking along `rd`: the fog colour, glowing towards the sun.
vec3 fogInscatter(vec3 rd) {
    vec3 base = lighting.fogColor.rgb;
    float s = pow(max(dot(rd, sunDirection()), 0.0), 8.0) * lighting.fogParams.w;
    vec3 sunTint = lighting.lights[0].colorIntensity.rgb;
    return base + sunTint * s * dot(base, vec3(0.2126, 0.7152, 0.0722));
}

// How much fog lies between the camera and a point `dist` away along
// `rd` (normalised): exponential height fog integrated analytically
// (Inigo Quilez, "Better Fog"). dist < 0 means "to infinity" (the sky).
float fogDepth(vec3 ro, vec3 rd, float dist) {
    float a = lighting.fogColor.a;
    if (a <= 0.0) return 0.0;
    float b = max(lighting.fogParams.x, 1e-4);
    float h = max(ro.y - lighting.fogParams.y, -40.0 / b); // keeps exp() finite deep under the fog height
    float base = a * exp(-h * b);
    float depth;
    if (dist < 0.0) {
        // Upward rays leave the fog; level or downward rays never do.
        depth = rd.y > 1e-3 ? base / (b * rd.y) : 1e6;
    } else {
        float k = dist * rd.y * b;
        depth = abs(k) < 1e-4 ? base * dist : base * (1.0 - exp(-k)) / (b * rd.y);
    }
    return depth;
}
// Fog::maxOpacity as a soft ceiling (khy::fogSoftCap). A hard min() made the fog stop growing dead where it met the cap, and
// towards the horizon the fog grows steeply, so that was a hard line across the sky (G387). Untouched up to half the cap, then
// an exponential approach that never quite arrives (slope 1 at the join, falling smoothly): no corner, no plateau edge.
// A cap of 1 (none) leaves the fog alone.
float fogSoftCap(float amount, float cap) {
    if (cap >= 1.0) return clamp(amount, 0.0, 1.0);
    float k0 = 0.5 * cap, room = cap - k0;
    if (amount <= k0) return max(amount, 0.0);
    return k0 + room * (1.0 - exp(-(amount - k0) / room));
}

float fogAmount(vec3 ro, vec3 rd, float dist) { return fogSoftCap(1.0 - exp(-fogDepth(ro, rd, dist)), lighting.fogParams.z); }


// ---- Ground mist (khy::GroundMist, docs/RENDERING_PRINCIPLES.md "Ground mist") ----
// Drawn per pixel along the view ray, exactly: no depth slices, so no rings round the camera when it
// looks down on the mist (task 96b; it used to live in the fog grid). Shaders that include
// pbr_common.glsl light it with the sun's shadow (khyMistSun); the rest light it fully.
#ifdef KHY_MIST_SHADOWED
float khyMistSun(vec3 p);
#endif

#ifndef KHY_GL_TIER
// (mist 0..2.5, ground y) at a world point (khy::GroundMist::drawnAt): the drawn grid, blended between
// its four nearest cells. The pattern, the change and the fade at the map's edge are in it already.
vec2 groundMistAt(vec2 xz) {
    float n = lighting.mistGrid.w;
    vec2 g = (xz - lighting.mistGrid.xy) * lighting.mistGrid.z - 0.5;
    if (any(lessThan(g, vec2(0.0))) || any(greaterThan(g, vec2(n - 1.0)))) return vec2(0.0, -1e6);
    // The index clamped as an int, after the conversion (task 124, docs/QUALITY.md): a NaN passes
    // both tests above and int(NaN) is undefined, so a broken ray must not read outside the buffer.
    int w = int(n);
    ivec2 i0 = clamp(ivec2(g), ivec2(0), ivec2(w - 1)), i1 = min(i0 + 1, ivec2(w - 1));
    vec2 t = g - vec2(i0);
    return mix(mix(mistCells[i0.y * w + i0.x], mistCells[i0.y * w + i1.x], t.x), mix(mistCells[i1.y * w + i0.x], mistCells[i1.y * w + i1.x], t.x), t.y);
}
// The mist's thickness (extinction per metre) averaged over the ray from p0 to p1, read once at the
// middle. Up and down the mist is a known curve (full at the ground, gone at its top, and more mist
// stands taller), so its average between the two heights is exact (khy::groundMistDepth on the CPU).
float groundMistAverage(vec3 p0, vec3 p1) {
    vec2 m = groundMistAt((p0.xz + p1.xz) * 0.5);
    float top = lighting.mistShape.x * m.x;
    if (top <= 1e-3) return 0.0;
    float h0 = min(p0.y, p1.y) - m.y, h1 = max(p0.y, p1.y) - m.y;
    float span = max(h1 - h0, 1e-3);
    if (h0 >= top || h1 <= 0.0) return 0.0;
    // f(s) = 3s^2 - 2s^3 with s = 1 - h / top; its integral over h is top * (s^3 - s^4 / 2).
    float sa = 1.0 - clamp(h0, 0.0, top) / top, sb = 1.0 - clamp(h1, 0.0, top) / top;
    float inside = top * ((sa * sa * sa - 0.5 * sa * sa * sa * sa) - (sb * sb * sb - 0.5 * sb * sb * sb * sb));
    return lighting.mistShape.y * m.x * inside / span;
}
#endif

// What reaches the camera from `color` seen `dist` away along `rd` (dist < 0: the sky) through the
// ground mist: the stretch of the ray inside the mist's slab, in even steps, each lit by the sky's
// fog colour, the sun (in its shadow where the shader has the shadow map) and the lamps.
vec3 groundMistAlong(vec3 color, vec3 ro, vec3 rd, float dist) {
#ifdef KHY_GL_TIER
    return color;
#else
    if ((kLite & 256) != 0 || lighting.mistGrid.w < 2.0) return color;
    float far = dist < 0.0 ? 1e5 : dist;
    // The slab between the lowest ground and the highest top, then the map's square.
    float t0 = 0.0, t1 = far;
    float lo = lighting.mistSlab.x, hi = lighting.mistSlab.y;
    if (abs(rd.y) > 1e-6) {
        float a = (lo - ro.y) / rd.y, b = (hi - ro.y) / rd.y;
        t0 = max(t0, min(a, b));
        t1 = min(t1, max(a, b));
    } else if (ro.y < lo || ro.y > hi) {
        return color;
    }
    vec2 boxMin = lighting.mistGrid.xy, boxMax = boxMin + vec2(lighting.mistGrid.w / lighting.mistGrid.z);
    for (int k = 0; k < 2; ++k) {
        float o = k == 0 ? ro.x : ro.z, d = k == 0 ? rd.x : rd.z;
        float mn = k == 0 ? boxMin.x : boxMin.y, mx = k == 0 ? boxMax.x : boxMax.y;
        if (abs(d) > 1e-6) {
            float a = (mn - o) / d, b = (mx - o) / d;
            t0 = max(t0, min(a, b));
            t1 = min(t1, max(a, b));
        } else if (o < mn || o > mx) {
            return color;
        }
    }
    if (t1 <= t0) return color;
    // mistShape.z even steps (khy::GroundMistSettings::drawSteps, 8 by default).
    int steps = clamp(int(lighting.mistShape.z), 1, 16);
    float step = (t1 - t0) / float(steps);
    // The light is the same along the stretch except the sun's shadow, so the steps only add up how
    // much the mist hides (hidden) and how much of that the sun lights (sunlit); the light comes after.
    float through = 1.0, hidden = 0.0, sunlit = 0.0;
    // G178 (Kees 14 Dec: "as if the mist makes the light reach farther"): the lamps read once at the stretch's middle lit the
    // mist in front of a far wall with a torch's light from metres away. Per step (mistShape.w > 0) each bit of mist takes the
    // lamps' light where it is, so a torch glows in a tight halo and the far room stays dark behind the mist.
    float lampGlow = lighting.mistShape.w;
    vec3 lampsAlong = vec3(0.0);
    for (int s = 0; s < steps; ++s) {
        vec3 p0 = ro + rd * (t0 + step * float(s)), p1 = p0 + rd * step;
        float sigma = groundMistAverage(p0, p1);
        if (sigma <= 0.0) continue;
        float t = exp(-sigma * step);
#ifdef KHY_MIST_SHADOWED
        float sun = lighting.ambient.a > 0.5 ? khyMistSun((p0 + p1) * 0.5) : 1.0;
#else
        float sun = 1.0;
#endif
        float w = through * (1.0 - t);
        hidden += w;
        sunlit += w * sun;
        if (lampGlow > 0.0) {
            // 178 r2 (PC 5d4b9a34d: the per-step mist still lit 14 m of room, brighter than no mist): a lamp lights only the mist
            // within its reach (mistSlab.z, 1.5 m), falling to nothing at its edge on top of the inverse square.
            vec3 at = (p0 + p1) * 0.5;
            float reach = max(lighting.mistSlab.z, 0.05);
            for (int i = 1; i < MAX_LIGHTS; ++i) {
                float intensity = lighting.lights[i].colorIntensity.a;
                if (intensity <= 0.0 || lighting.lights[i].directionOrPosition.w < 0.5) continue;
                float d = length(lighting.lights[i].directionOrPosition.xyz - at);
                if (d >= reach) continue;
                float k = 1.0 - d / reach;
                lampsAlong += w * lighting.lights[i].colorIntensity.rgb * intensity * (k * k / (1.0 + d * d)) * spotShare(i, at); // G837: a spot lights only the mist in its cone
            }
        }
        through *= t;
        if (through < 0.003) break;
    }
    if (hidden <= 0.0) return color;
    // Each step's light: the sky's fog colour (a third of it in the sun's shadow), the sun's glow
    // where it is lit, and the lamps, once, at the middle of the stretch (their light changes slowly
    // over a few metres).
    vec3 base = lighting.fogColor.rgb;
    float glow = pow(max(dot(rd, sunDirection()), 0.0), 8.0) * lighting.fogParams.w;
    vec3 sunLight = lighting.lights[0].colorIntensity.rgb * glow * dot(base, vec3(0.2126, 0.7152, 0.0722));
    vec3 mid = ro + rd * (0.5 * (t0 + t1));
    vec3 lamps = vec3(0.0);
    if (lampGlow > 0.0) {
        lamps = lampsAlong * (lampGlow / (4.0 * 3.14159265)); // already weighted by each step's share
    } else {
        for (int i = 1; i < MAX_LIGHTS; ++i) {
            float intensity = lighting.lights[i].colorIntensity.a;
            if (intensity <= 0.0 || lighting.lights[i].directionOrPosition.w < 0.5) continue;
            lamps += lighting.lights[i].colorIntensity.rgb * intensity * lightFalloff(i, mid) * (1.0 / (4.0 * 3.14159265));
        }
        lamps *= hidden;
    }
    // With lampGlow (the per-step mist) the mist has no light of its own: no fog colour, no sun, only what it hides
    // (darker, toward black) and the lamps' halos (178 r2: the fog colour and sun terms lifted the whole room to a tan haze).
    vec3 scattered = lampGlow > 0.0 ? lamps : base * (0.35 * hidden + 0.65 * sunlit) + sunLight * sunlit + lamps;
    return color * through + scattered;
#endif
}

// What reaches the camera from `color` seen `dist` away along `rd` (dist < 0:
// the sky). With volumetric fog: the lit fog in the grid up to its far
// distance (shafts and halos; the CPU copy is khy::integrateFogColumn),
// then the analytic fog beyond it. Without: the analytic fog alone.
vec3 fogAlong(vec3 color, vec3 ro, vec3 rd, float dist) {
    color = groundMistAlong(color, ro, rd, dist); // the mist lies under the fog: the fog covers it as it covers the ground
    if (lighting.fogColor.a <= 0.0) return color;
#ifdef KHY_GL_TIER
    return mix(color, fogInscatter(rd), fogAmount(ro, rd, dist)); // the analytic fog
#else
    if ((kLite & 512) != 0 || lighting.fogVolume.x < 0.5) return mix(color, fogInscatter(rd), fogAmount(ro, rd, dist));
    float near = lighting.fogVolume.y, far = lighting.fogVolume.z, slices = lighting.fogVolume.w;
    float inside = dist < 0.0 ? far : min(dist, far);
    vec4 c = lighting.viewProj * vec4(ro + rd * inside, 1.0);
    float s = slices * log(max(inside, 1e-4) / near) / log(far / near);
    vec4 v = texture(fogVolumeImage, vec3(c.xy / c.w * 0.5 + 0.5, (s - 0.5) / slices));
    // Past the grid: the analytic fog from its far distance on.
    float tail = (dist < 0.0 || dist > far) ? 1.0 - exp(-max(fogDepth(ro, rd, dist) - fogDepth(ro, rd, far), 0.0)) : 0.0;
    vec3 scattered = v.rgb + v.a * tail * fogInscatter(rd);
    float through = v.a * (1.0 - tail);
    // The analytic fog's cap (Fog::maxOpacity), so far hills never vanish.
    float amount = 1.0 - through, cap = lighting.fogParams.z;
    if (amount > 1e-4) {
        float capped = fogSoftCap(amount, cap);
        scattered *= capped / amount;
        through = 1.0 - capped;
    }
    return color * through + scattered;
#endif
}

vec3 applyFog(vec3 color, vec3 worldPos) {
    if ((kLite & 64) != 0) return color;
    if (lighting.fogColor.a <= 0.0 && lighting.mistGrid.w < 2.0) return color;
    vec3 ro = lighting.cameraPos.xyz;
    vec3 d = worldPos - ro;
    float dist = length(d);
    if (dist < 1e-4) return color;
    return fogAlong(color, ro, d / dist, dist);
}

#endif
