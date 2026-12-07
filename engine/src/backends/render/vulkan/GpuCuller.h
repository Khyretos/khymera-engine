#pragma once

// GPU culling's Vulkan side (docs/OPTIMIZATION.md #58): keeps the slots of
// khy::GpuCullSlots on the GPU, runs engine/shaders/gpu_cull.comp for every pass
// (each view and each of its shadow cascades) and leaves an instance list
// and one VkDrawIndexedIndirectCommand per model part, level and pass for
// ModelModule's instanced pipelines to draw.

#include "Buffer.h"
#include "HiZOcclusion.h"
#include "khy/GpuCulling.h"
#include "khy/rhi/CommandList.h"
#include "khy/LodChain.h"
#include "VulkanRenderer.h"

#include <glm/glm.hpp>
#include <volk.h>

#include <array>
#include <memory>
#include <vector>

namespace khy {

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
        LodLimits limits; // khy::lodLimits: the CPU's own (exact) decision
        // Cross-fades (first view, as ModelModule's): `fadePass` is an extra pass with view 0's planes that gets
        // the fading copies at the level they leave; ~0u: fades off. fadeStep: dt / the fade's seconds, worked
        // out on the CPU (as khy::advanceLodFade), 0 when no time passed.
        uint32_t fadePass = ~0u;
        float fadeStep = 0.0f;
        // PF6, per pass (empty: none): copies whose world bounds' half diagonal is under it are skipped there
        // (sun cascades: casters too small for its texels; ModelModule::mightBeVisible makes the same test).
        std::vector<float> minRadius;
        // PF6, per pass (empty: none): how many levels coarser than the camera's a pass draws its copies (the far sun cascades'
        // casters; limits.y bits 4 up in the shader). The cross-fade pass and the views stay at 0.
        std::vector<uint8_t> lodBias;
        // PF7 occlusion: pass 0 (the first view's camera) is left for recordLate(), which tests it against the
        // depth pyramid (hiz()); `occluders` is a pass with view 0's planes that gets only the copies pass 0
        // saw last frame, for the occluders' depth drawn in between. viewProj: that camera's.
        struct Occlusion {
            bool on = false;
            uint32_t occluders = ~0u;
            glm::mat4 viewProj{ 1.0f };
        } occlusion;
    };
    static constexpr uint32_t kLodStateBytes = 16; // gpu_cull.comp's LodState
    // One instance the shader writes: ModelModule::InstanceGpu (matrix, tint, fade range).
    static constexpr uint32_t kInstanceStride = 96;
    static constexpr uint32_t kMaxPasses = 21; // kMaxViews x (1 + cascades), and the cross-fade pass

    explicit GpuCuller(VulkanDevice& device);
    ~GpuCuller();
    GpuCuller(const GpuCuller&) = delete;
    GpuCuller& operator=(const GpuCuller&) = delete;

    void setLayout(Layout layout);
    const Layout& layout() const { return m_layout; }

    // Records the culling for `planes.size()` passes (6 planes each, as
    // khy::Frustum) into `cmd`, outside any render pass, after sending the
    // dirty slots. Afterwards the draws may be recorded.
    void record(VkCommandBuffer cmd, uint32_t frame, GpuCullSlots& slots, const std::vector<std::array<glm::vec4, 6>>& planes, const Lod& lod);

    // Developer check (ModelModule's KHY_LOD_DUMP): copy the level state at the next record(); takeLodDump gives
    // it back (4 uints per slot: serial << 4 | level, fade-from level, fade as float bits, 0) a few frames later.
    void requestLodDump() { m_lodDumpWanted = true; }
    bool takeLodDump(uint32_t frame, std::vector<uint32_t>& out);

    void record(rhi::CommandList& list, uint32_t frame, GpuCullSlots& slots, const std::vector<std::array<glm::vec4, 6>>& planes, const Lod& lod);
    // PF7: after record() with occlusion on, the occluders' pass drawn into hiz() and its pyramid built:
    // pass 0's culling against it, and which copies it saw (the next frame's occluders).
    void recordLate(VkCommandBuffer cmd, uint32_t frame);
    void recordLate(rhi::CommandList& list, uint32_t frame);
    HiZOcclusion& hiz() { return *m_hiz; }
    rhi::BufferRef instancesRef() const;
    rhi::BufferRef commandsRef() const;
    VkBuffer instances() const { return m_out ? m_out->handle() : VK_NULL_HANDLE; }
    VkBuffer commands() const { return m_commands ? m_commands->handle() : VK_NULL_HANDLE; }
    VkDeviceSize commandOffset(uint32_t pass, uint32_t draw) const;
    static constexpr uint32_t kCommandStride = 20; // VkDrawIndexedIndirectCommand

private:
    void ensureCapacity(uint32_t slots, uint32_t passes);
    void writeSets();

    VulkanDevice& m_device;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_pyramidLayout = VK_NULL_HANDLE; // set 1: the depth pyramid (PF7)
    std::array<VkDescriptorSet, Renderer::kMaxFramesInFlight> m_pyramidSets{};
    std::array<uint64_t, Renderer::kMaxFramesInFlight> m_pyramidVersion{};
    std::unique_ptr<HiZOcclusion> m_hiz;
    struct Late {
        bool pending = false;
        uint32_t frame = 0, slotGroups = 0, drawCount = 0;
        std::array<uint32_t, 32> push{}; // the record's push constants (CullPush, 128 bytes)
    } m_late;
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
    std::unique_ptr<Buffer> m_lodDump;
    bool m_lodDumpWanted = false;
    uint32_t m_lodDumpSlots = 0, m_lodDumpFrame = 0, m_lodDumpAge = 0;
    bool m_lodsCleared = false; // a new levels buffer is zeroed once, on the GPU
};

} // namespace khy
