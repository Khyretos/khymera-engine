#pragma once

#include <glm/glm.hpp>

#include <cstdint>

namespace khy {

// How a ray hit looks (one per instance; the instance's custom index is its
// place in the table the shader reads, std430, 48 bytes): its colour, and in
// classic ray tracing where its vertices are, so the hit gets its real
// normal (and vertex colour) instead of a stand-in's flat look.
struct RayMaterial {
    glm::vec4 color{1.0f};         // linear albedo (times the vertex colour when there is one)
    uint64_t vertices = 0;         // GPU address (rhi::Buffer::gpuAddress); 0: a stand-in, no vertex data
    uint64_t indices = 0;          // uint32 triangle list
    uint32_t stride = 0;           // bytes per vertex
    uint32_t normalOffset = 0;     // bytes to the normal (3 floats)
    uint32_t colorOffset = ~0u;    // bytes to an sRGB vertex colour (3 floats), ~0u: none
    uint32_t unused = 0;
};
static_assert(sizeof(RayMaterial) == 48, "matches shaders/reflect.glsl's RayMaterial");

} // namespace khy
