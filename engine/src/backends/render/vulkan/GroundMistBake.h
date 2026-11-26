#pragma once
// Credit: see kke/GroundMist.h.

#include "Buffer.h"

#include <glm/glm.hpp>
#include <volk.h>

#include <memory>

namespace kke {

class VulkanDevice;

// Ground mist (kke::GroundMist, task 96c): one compute dispatch a frame
// (engine/shaders/ground_mist_bake.comp) works out the drawn mist per drawn cell
// (the resting pattern plus the change, and the ground) from the map the CPU
// uploaded, so the lit shaders' steps read it instead of working the pattern out
// per pixel (kke::LightingBuffer binding 26, lighting_ubo.glsl groundMistAt).
// One output buffer per frame in flight. Owned by kke::LightingBuffer.
class GroundMistBake {
public:
    static constexpr uint32_t kSlots = 2; // kke::LightingBuffer::kSlotCount
    struct Push {
        glm::vec4 grid;      // the map's corner (x, z), map cells per metre, map cells per side
        glm::vec4 rest;      // where the pattern starts, 1 / patch size, the rolling's reach, its phase
        glm::vec4 drift;     // how far the pattern drifted (m, x and z), the change grid's drift (m)
        glm::vec4 drawnGrid; // drawn cells per side, drawn cells per metre
    };

    explicit GroundMistBake(VulkanDevice& device);
    ~GroundMistBake();
    GroundMistBake(const GroundMistBake&) = delete;
    GroundMistBake& operator=(const GroundMistBake&) = delete;

    // The output for frame slot `slot` with `side` drawn cells per side, reading `cells` (the map
    // the CPU uploaded for that slot). The slot's last frame is done (its fence came first).
    VkBuffer prepare(uint32_t slot, VkBuffer cells, uint32_t side);
    // Records the dispatch for that slot, outside any render pass, before the scene's lit shaders.
    void record(VkCommandBuffer cmd, uint32_t slot, const Push& push);

private:
    VulkanDevice& m_device;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_sets[kSlots] = {};
    std::unique_ptr<Buffer> m_out[kSlots];
    uint32_t m_side[kSlots] = {};
    VkBuffer m_cells[kSlots] = {};
};

} // namespace kke
