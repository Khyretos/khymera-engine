#pragma once

// GPU culling's Vulkan side (docs/OPTIMIZATION.md #58): keeps the slots of
// kke::GpuCullSlots on the GPU, runs shaders/gpu_cull.comp for every pass
// (each view and each of its shadow cascades) and leaves an instance list
// and one VkDrawIndexedIndirectCommand per model part, level and pass for
// ModelModule's instanced pipelines to draw.

#include "kke/Buffer.h"
#include "kke/GpuCulling.h"
#include "kke/LodChain.h"
#include "kke/Renderer.h"

#include <glm/glm.hpp>
#include <volk.h>

#include <array>
#include <memory>
#include <vector>

namespace kke {

class VulkanDevice;

class GpuCuller {
public:
    // One draw: a group's level and a model part's indices.
    struct Draw {
        uint32_t groupLevel = 0; // group * levels + level
        uint32_t indexCount = 0;
        uint32_t firstIndex = 0;
        int32_t vertexOffset = 0;
    };
    // The groups and draws change only when copies are added, removed or
    // re-textured, or a model gets levels of detail.
    struct Layout {
        std::vector<glm::uvec2> groups; // x first instance (of a pass), y levels it has
        uint32_t levels = 1;            // levels per group in the counts
        uint32_t capacity = 0;          // instances per pass
        std::vector<Draw> draws;
    };
    struct Lod {
        bool on = false;
        glm::vec3 eye{ 0.0f };
        LodLimits limits; // kke::lodLimits: the CPU's own (exact) decision
    };
    // One instance the shader writes: ModelModule::InstanceGpu (matrix, tint, fade range).
    static constexpr uint32_t kInstanceStride = 96;
    static constexpr uint32_t kMaxPasses = 20; // kMaxViews x (1 + cascades)

    explicit GpuCuller(VulkanDevice& device);
    ~GpuCuller();
    GpuCuller(const GpuCuller&) = delete;
    GpuCuller& operator=(const GpuCuller&) = delete;

    void setLayout(Layout layout);
    const Layout& layout() const { return m_layout; }

    // Records the culling for `planes.size()` passes (6 planes each, as
    // kke::Frustum) into `cmd`, outside any render pass, after sending the
    // dirty slots. Afterwards the draws may be recorded.
    void record(VkCommandBuffer cmd, uint32_t frame, GpuCullSlots& slots, const std::vector<std::array<glm::vec4, 6>>& planes, const Lod& lod);

    VkBuffer instances() const { return m_out ? m_out->handle() : VK_NULL_HANDLE; }
    VkBuffer commands() const { return m_commands ? m_commands->handle() : VK_NULL_HANDLE; }
    VkDeviceSize commandOffset(uint32_t pass, uint32_t draw) const;
    static constexpr uint32_t kCommandStride = 20; // VkDrawIndexedIndirectCommand

private:
    void ensureCapacity(uint32_t slots, uint32_t passes);
    void writeSets();

    VulkanDevice& m_device;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_pipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, Renderer::kMaxFramesInFlight> m_sets{};

    Layout m_layout;
    uint64_t m_layoutVersion = 0;
    uint32_t m_slotCapacity = 0, m_passCapacity = 0;
    uint32_t m_instanceCapacity = 0, m_countCapacity = 0, m_drawCapacity = 0, m_groupCapacity = 0;
    // GPU only: shared by both frames in flight (the GPU runs them in order,
    // and record() waits for the last frame's draws before writing).
    std::unique_ptr<Buffer> m_slotBuffer, m_counts, m_cursors, m_lods, m_out, m_commands;
    struct Frame {
        std::unique_ptr<Buffer> staging, views, groups, draws;
        uint32_t stagingCapacity = 0;
        uint64_t layoutVersion = ~0ull;
    };
    std::array<Frame, Renderer::kMaxFramesInFlight> m_frames;
    bool m_setsStale = true;
    bool m_lodsCleared = false; // a new levels buffer is zeroed once, on the GPU
};

} // namespace kke
