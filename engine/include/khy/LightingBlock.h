#pragma once

#include "khy/Sky.h"

#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

namespace khy {

struct Lighting;
struct SkyEnvironment;

// The lighting uniform block every lit shader reads (set 0, binding 0; shaders/lighting_ubo.glsl), as
// bytes: the same on every backend. The Vulkan backend's LightingBuffer uploads it each frame with its
// images' fields; the GL tier (khy/GlFrame.h) and tools (khy_gl_view) upload what compose() makes.
struct LightingBlock {
    // The bytes update() would upload, with the compute-made images and buffers off
    // (no GI, reflections, fog volume, many lights, decals, ray or contact shadows,
    // probes): what the GL tier's lighting block holds (docs/plans/rhi.md R2).
    // `envLevels`: the environment map's mip count (0: none); `life` and `skyTime` as setSky's.
    // The volumetric clouds are off (the flat layer), as their noise is a compute-made image.
    static std::vector<uint8_t> compose(const Lighting& lighting, const glm::vec3& cameraPos, const glm::mat4& lightViewProj, const glm::mat4& viewProj,
                                        const SkyEnvironment* sky = nullptr, uint32_t envLevels = 0, const SkyLife& life = {}, float skyTime = 0.0f,
                                        const glm::vec4* shadowTiles = nullptr,
                                        const glm::vec4* cascadeScaleOffsets = nullptr, const glm::mat4* pointViewProjs = nullptr,
                                        const glm::vec4* pointTiles = nullptr);
};

} // namespace khy
