#pragma once
// Credit: see khy/ClusteredLights.h.

#include "Buffer.h"
#include "khy/ClusteredLights.h"
#include "VulkanRenderer.h"

#include <glm/glm.hpp>
#include <volk.h>

#include <memory>
#include <vector>

namespace khy {

class VulkanDevice;

// Many lights (ENG-F08, khy/ClusteredLights.h): the lights past the 16 key
// ones go into a storage buffer each frame, and one compute dispatch
// (engine/shaders/cluster_lights.comp) lists per cell of the view the ones that
// touch it. The lit shaders read all three buffers (khy::LightingBuffer
// bindings 9-11). Buffers per frame in flight.
class ClusterLightPass {
public:
    static constexpr uint32_t kMaxLights = 1024;
    struct GpuLight {
        glm::vec4 positionRange;  // xyz = world position, w = reach
        glm::vec4 colorIntensity; // rgb = colour, a = intensity (negative: it fades with the square of the distance too)
        // Task 133i: xyz = its room's middle (Light::clipCentre), w = its range (the fade's window: the
        // reach above can be shorter, to the room's far corner, Light::clippedReach); xyz = half the
        // room's size (Light::clipHalf; x 0: no room), w = the room's turn (Light::clipYaw, radians).
        // The cells list by positionRange alone.
        glm::vec4 clipCentreRange{ 0.0f };
        glm::vec4 clipHalfYaw{ 0.0f };
        // G837: a spot's cone (Light::spotCone): (0, 0, 0, 1), no spot, lets the light through everywhere. The cells list a
        // spot by its whole sphere all the same.
        glm::vec4 cone{ 0.0f, 0.0f, 0.0f, 1.0f };
    };
    static_assert(sizeof(GpuLight) == 80, "the shaders' ManyLight (lighting_ubo.glsl, cluster_lights.comp)");

    ClusterLightPass(VulkanDevice& device, const ClusterGrid& grid);
    ~ClusterLightPass();
    ClusterLightPass(const ClusterLightPass&) = delete;
    ClusterLightPass& operator=(const ClusterLightPass&) = delete;

    // This frame's lights (at most kMaxLights are used) into frame slot `frame`'s buffer.
    void upload(uint32_t frame, const std::vector<GpuLight>& lights);
    // Lists them per cell for camera `view` / `proj`, outside any render pass, before the scene.
    void record(VkCommandBuffer cmd, uint32_t frame, const glm::mat4& view, const glm::mat4& proj);
    VkBuffer lights(uint32_t frame) const { return m_slots[frame % Renderer::kMaxFramesInFlight].lights->handle(); }
    VkBuffer counts(uint32_t frame) const { return m_slots[frame % Renderer::kMaxFramesInFlight].counts->handle(); }
    VkBuffer indices(uint32_t frame) const { return m_slots[frame % Renderer::kMaxFramesInFlight].indices->handle(); }
    uint32_t count(uint32_t frame) const { return m_slots[frame % Renderer::kMaxFramesInFlight].count; }
    const ClusterGrid& grid() const { return m_grid; }

private:
    struct Slot {
        std::unique_ptr<Buffer> lights, counts, indices;
        uint32_t count = 0;
    };
    VulkanDevice& m_device;
    ClusterGrid m_grid;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_sets[Renderer::kMaxFramesInFlight] = {};
    Slot m_slots[Renderer::kMaxFramesInFlight];
};

} // namespace khy
