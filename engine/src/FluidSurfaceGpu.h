#pragma once

// The render backend's side of FluidSurfaceRenderer (implemented in engine/src/backends/render/vulkan/FluidSurfaceGpu.cpp):
// the offscreen sphere pass (linear depth + colour), the clear water thickness pass, the depth blur and the two full screen
// draws. FluidSurfaceRenderer keeps the settings, the editor watch and what each pass is given, and never names the graphics API.

#include "kke/FluidSurface.h"
#include "kke/rhi/CommandList.h"

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace kke {

// What the shaders read as push constants (shaders/fluid_blur.comp, fluid_composite.frag, fluid_water.frag).
struct FluidBlurPush { glm::ivec2 dir; float projScale; float worldRadius; float depthFalloff; int32_t mode; };
struct FluidCompositePush { glm::mat4 invProj; glm::mat4 invView; };
struct FluidWaterPush { glm::mat4 invProj; glm::vec4 toWorld[3]; glm::vec4 deepRefract; };
static_assert(sizeof(FluidWaterPush) == 128, "fluid_water.frag's push constants");

struct FluidSurfaceRenderer::Gpu {
    static std::unique_ptr<Gpu> make(Application& app);
    virtual ~Gpu() = default;

    // The offscreen pictures follow the window: (re)made when the size changes. Waits for the GPU first when it does.
    virtual void resize(uint32_t width, uint32_t height) = 0;
    // This frame slot's particles, one instance each.
    virtual void upload(uint32_t frame, const std::vector<Particle>& particles) = 0;
    // 1. The first `depthCount` spheres -> linear depth + colour. `forward`: the camera's forward axis.
    virtual void drawSpheres(rhi::CommandList& list, uint32_t frame, rhi::BindGroup lighting, const glm::vec4& forward, uint32_t depthCount) = 0;
    // 1b. Clear water: how much water each pixel looks through. `params`: (particle volume, soft thickness 0/1, 0, 0).
    virtual void drawThickness(rhi::CommandList& list, uint32_t frame, rhi::BindGroup lighting, const glm::vec4& params, uint32_t count) = 0;
    // 2. The depth blur: one compute pass each, alternating z -> tmp and tmp -> z (an even count ends in z).
    virtual void blur(rhi::CommandList& list, const std::vector<FluidBlurPush>& passes) = 0;
    // In the scene pass: the blurred liquid over the scene, or the see-through clear water surface.
    virtual void composite(rhi::CommandList& list, rhi::BindGroup lighting, const FluidCompositePush& push) = 0;
    virtual void water(rhi::CommandList& list, rhi::BindGroup lighting, const FluidWaterPush& push) = 0;
};

} // namespace kke
