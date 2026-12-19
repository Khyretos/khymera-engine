#pragma once

#include "khy/Sky.h"

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

namespace khy {

struct Lighting;
struct SkyEnvironment;

// For a renderer without the many-lights pass (the GL tier draws the 16 key lights only): of the point lights
// in both lists (Lighting::lights from slot 2 on, and manyLights), those reaching nearest to `eye` take the key
// slots; the rest are off. Slots 0 and 1 (the sun and the mood's fill) and directional lights stay. Call it on a
// copy: manyLights comes back empty.
void foldManyLights(Lighting& lighting, const glm::vec3& eye);

// The lighting uniform block every lit shader reads (set 0, binding 0; shaders/lighting_ubo.glsl), as
// bytes: the same on every backend. The Vulkan backend's LightingBuffer uploads it each frame with its
// images' fields; the GL tier (khy/GlFrame.h) and tools (khy_gl_view) upload what compose() makes.
struct LightingBlock {
    // The bytes update() would upload, with the compute-made images and buffers off
    // (no GI, reflections, fog volume, many lights, decals, ray or contact shadows,
    // probes): what the GL tier's lighting block holds (docs/plans/rhi.md R2).
    // `envLevels`: the environment map's mip count (0: none); `life` and `skyTime` as setSky's.
    // cloudLayer.w carries life.cloudVolume (G911: the GL tier draws cumulus heaps for it; Vulkan sets it again once its
    // cloud noise is bound, 0 until then). `cutout`: the view's own
    // player's camera cutout (Application::View::cutout, G614); -1: the one nearest the camera.
    static std::vector<uint8_t> compose(const Lighting& lighting, const glm::vec3& cameraPos, const glm::mat4& lightViewProj, const glm::mat4& viewProj,
                                        const SkyEnvironment* sky = nullptr, uint32_t envLevels = 0, const SkyLife& life = {}, float skyTime = 0.0f,
                                        const glm::vec4* shadowTiles = nullptr,
                                        const glm::vec4* cascadeScaleOffsets = nullptr, const glm::mat4* pointViewProjs = nullptr,
                                        const glm::vec4* pointTiles = nullptr, int cutout = -1);
};

} // namespace khy
