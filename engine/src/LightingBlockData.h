#pragma once

// The lighting block's bytes (set 0, binding 0 of every lit pipeline; shaders/lighting_ubo.glsl),
// shared by every backend: khy::LightingBlock::compose fills it for the GL tier and tools,
// the Vulkan backend's LightingBuffer adds its images' fields and uploads it.

#include "khy/Application.h"
#include "khy/LightPortals.h"
#include "khy/ShadowMap.h"
#include "khy/Sky.h"

#include <glm/glm.hpp>

namespace khy::lighting {

// Mirrors cube.frag's `LightingUBO` GLSL block byte-for-byte. Every
// field is a vec4 deliberately, even where fewer components are
// meaningful -- std140 (the layout Vulkan UBOs use) pads vec3 up to
// vec4-alignment anyway, so using vec4 throughout sidesteps that
// padding rather than fighting it with manual alignas() bookkeeping.
struct GPULight {
    glm::vec4 directionOrPosition; // xyz = direction or position; w = 1.0 if positional (point), 0.0 if directional
    glm::vec4 colorIntensity;      // rgb = color; a = intensity (<=0 means "treat as disabled")
    glm::vec4 params;              // x = range in metres (0 = no falloff), y = point-shadow slot (Lighting::pointShadowSlots, -1 = none), z = 1: ray-traced shadow (Lighting::rayShadowLight), w = 1: inverse-square falloff (Light::inverseSquare)
};

struct LightingUBOData {
    GPULight lights[Lighting::kMaxLights];
    glm::vec4 ambient;   // rgb = ambient color; a unused (padding)
    glm::vec4 cameraPos; // rgb = world-space camera position, needed for specular; a unused
    glm::mat4 lightViewProj; // appended -- see ShadowMap.h
    glm::mat4 viewProj; // appended -- the real camera's view*proj, computed once here instead of
                         // redundantly inside every single object's own push constants (see
                         // PBRPushConstants in cube.vert/frag's own comment for why that mattered:
                         // freeing this 64 bytes out of the push constant was what made room for
                         // real per-object metallic/roughness within the 128-byte guaranteed-minimum
                         // push constant limit)
    // The sky and fog (khy/Sky.h); engine/shaders/lighting_ubo.glsl names each.
    // The curve, exposure and look are the tone-map pass's (khy/ToneMap.h).
    glm::vec4 skyZenith;
    glm::vec4 skyHorizon;
    glm::vec4 skyGround;
    glm::vec4 sunDisc;
    glm::vec4 sunGlow;
    glm::vec4 fogColor;
    glm::vec4 fogParams;
    glm::vec4 ambientSH[9];
    glm::vec4 shadowTiles[ShadowMap::kCascades];        // each cascade's tile of the shadow map: x, y (top left), width, height in 0..1
    glm::vec4 cascadeScaleOffset[ShadowMap::kCascades]; // cascade c's clip xy = the far cascade's xy * (x, y) + (z, w)
    glm::mat4 pointShadowViewProj[ShadowMap::kMaxPointShadows * ShadowMap::kPointFaces]; // light * kPointFaces + face (ShadowMap::pointFaceViewProj)
    glm::vec4 pointShadowTiles[ShadowMap::kMaxPointShadows * ShadowMap::kPointFaces];    // that face's tile of the point map: x, y, width, height in 0..1
    glm::vec4 envMap; // x = the reflections' top mip (levels - 1), 0 = no map: reflect the ambient SH
    glm::mat4 giViewProj; // the camera the screen-space GI images were made with (ENG-F01)
    glm::vec4 gi;         // x = 1 when they hold a frame's result, yz = their size in pixels, w = KHY_GI_VIEW
    glm::mat4 reflViewProj; // the camera the reflection images were made with (ENG-F02)
    glm::vec4 refl;         // x = 1 when they hold a frame's result, yz = their size, w = the roughest surface they're for
    glm::vec4 behind;       // x = 1 when this frame's behind image is there (refraction, ENG-F02 part 4), yz = its size, w = 1 when it is there at all (the heat haze, task 203)
    glm::vec4 fogVolume;    // x = 1 when volumetric fog is on (ENG-F03), y = its near distance, z = its far distance, w = its slices
    glm::mat4 shadowRayViewProj; // the camera the shadow rays were cast with (ENG-F07)
    glm::vec4 shadowRays;        // x = 1 when they hold a frame's result, yz = their size, w = reprojection slack
    glm::vec4 clusterParams;     // x = how many many-lights (ENG-F08), y = the first slice's end, z = far distance, w = 1: walk them all
    glm::vec4 clusterGrid;       // cells across, down, deep; lights a cell lists at most
    glm::vec4 clusterScreen;     // the scene's size in pixels
    glm::vec4 decalParams;       // x = how many decals (ENG-F12; 0 = none), y = the first slice's end, z = far distance of their cells
    glm::vec4 decalScreen;       // xy = the scene's size in pixels (their cells')
    glm::mat4 contactViewProj;   // the camera the contact shadows were marched with (ENG-F16)
    glm::vec4 contactShadows;    // x = 1 when they hold a frame's result, yz = their size, w = reprojection slack
    glm::vec4 moon;              // xyz = towards the moon (ENG-F82), w = its brightness (0 = none)
    glm::vec4 night;             // x = stars 0..1, y = their rotation (rad), z = moon phase, w = 1: lights[0] is the moon
    glm::vec4 probeMin;          // light probes (ENG-F15): xyz = the first probe, w = 1 when there are probes
    glm::vec4 probeCell;         // xyz = metres between probes, w = cells past the box they fade over
    glm::vec4 probeDims;         // xyz = probes on each axis
    glm::vec4 portalInfo;        // light portals (ENG-F17): x = how many, y = the sky's share left inside their rooms
    glm::vec4 portals[LightPortals::kMax * 5]; // center + intensity, halfU + tint.r, halfV + tint.g, roomMin + tint.b, roomMax
    glm::vec4 weather;           // ENG-F81: x = wetness, y = snow cover, z = cloud cover, w = 0
    glm::vec4 cloudLayer;        // xy = the clouds' drift (m), z = their height above the camera (m), w = the volumetric clouds (0..1, 0 = the flat layer)
    glm::vec4 skyLife;           // khy::SkyLife as drawn: x = twinkle, y = star colours, z = Milky Way, w = meteors
    glm::vec4 cloudLife;         // x = cloud shape phase, y = cloud light, z = cloud shadows, w = sky time (s)
    glm::vec4 cloudWind;         // xy = the wind (m/s, x and z), z = lightning flash, w = cloud motion
    glm::vec4 cloudImage;        // x = 1: the cloud pass drew this frame's clouds, yz = 1 / the scene's size, w = history kept
    glm::vec4 cloudGlow;         // x = the sunset glow under the clouds
    glm::vec4 mistGrid;          // ground mist (khy::GroundMist): the drawn grid, xy = its corner, z = drawn cells per metre, w = per side (0 = none)
    glm::vec4 mistShape;         // x = metres of mist where full, y = extinction per metre there, z = steps along a ray, w = lamps' glow per step (0: once at the middle)
    glm::vec4 cutout;            // the camera cutout (khy::Lighting::cutouts, the one nearest the camera): xyz = the player's middle, w = radius (0 = none)
    glm::vec4 mistSlab;          // x = the lowest ground under the map, y = the highest the mist can stand (world y), z = a lamp's reach in the per-step mist (m)
    glm::vec4 cutoutView;        // the wide see-through circle (khy::Lighting::CameraCutout::screenShare): x = the share of the screen (0 = none), y = how see-through the rest of the wall in the way is, z = how see-through inside the circle (Lighting::CameraCutout::inner), w = 1 for the camera fade (Lighting::seeThroughBlend: no pattern)
    glm::vec4 toon;              // khy::Lighting::Toon: x = bands (0 off), y = edge softness, z = kinds mask, w = strength (0 smooth .. 1 banded)
    // G837: each key light's spot cone (Light::spotCone, khy/SpotLight.h): xyz = axis / (cos inner - cos outer), w = -cos outer
    // times the same; (0, 0, 0, 1) for a light that is no spot. Last in the block, so the shaders that declare only its
    // start (the vertex shaders' own copies of GPULight) keep their offsets.
    glm::vec4 spotCones[Lighting::kMaxLights];
};
static_assert(sizeof(LightingUBOData) == Lighting::kMaxLights * 3 * 16 + 2 * 16 + 2 * 64 + 7 * 16 + 9 * 16 + 2 * ShadowMap::kCascades * 16 + ShadowMap::kMaxPointShadows * ShadowMap::kPointFaces * (64 + 16) + 16 + 64 + 16 + 64 + 16 + 16 + 16 + 64 + 16 + 3 * 16 + 2 * 16 + 64 + 16 + 2 * 16 + 3 * 16 + 16 + LightPortals::kMax * 5 * 16 + 7 * 16 + 5 * 16 + 16 + Lighting::kMaxLights * 16, "must match shaders/lighting_ubo.glsl");
static_assert(ShadowMap::kMaxPointShadows <= Lighting::kMaxLights, "every point-shadow slot needs a light");


// What the frame's lighting block holds apart from the compute-made images and
// buffers (those are LightingBuffer's own state; off here): the lights, the
// sky, fog, shadow tiles, night, weather, the living sky and portals.
void composeShared(LightingUBOData& data, const Lighting& lighting, const glm::vec3& cameraPos, const glm::mat4& lightViewProj, const glm::mat4& viewProj,
                   const SkyEnvironment* sky, const glm::vec4* shadowTiles, const glm::vec4* cascadeScaleOffsets, const glm::mat4* pointViewProjs,
                   const glm::vec4* pointTiles, const SkyLife& life, float skyTime, int cutout = -1);

} // namespace khy::lighting
