#pragma once

#include "kke/rhi/CommandList.h"

#include <volk.h>

#include <array>
#include <bit>
#include <cstdint>
#include <type_traits>

namespace kke::rhi {

// The command list on Vulkan (docs/plans/rhi.md): each call is the one
// vkCmd* it stands for, into the frame's command buffer.
class VulkanCommandList final : public CommandList {
public:
    explicit VulkanCommandList(VkCommandBuffer cmd = VK_NULL_HANDLE) : m_cmd(cmd) {}
    // Starts using a Vulkan command buffer.
    void reset(VkCommandBuffer cmd) { m_cmd = cmd; }
    // The Vulkan command buffer.
    VkCommandBuffer commandBuffer() const { return m_cmd; }
    // The Vulkan command buffer of a command list (on Vulkan, every one is a VulkanCommandList).
    static VkCommandBuffer vk(const CommandList& list) { return static_cast<const VulkanCommandList&>(list).m_cmd; }
    static VkCommandBuffer vk(const CommandList* list) { return list ? vk(*list) : VK_NULL_HANDLE; }

    // Vulkan's handles as RHI handles (a pointer on 64-bit builds, an integer on 32-bit ones).
    template <typename H> static uint64_t toHandle(H h) {
        if constexpr (std::is_pointer_v<H>) return reinterpret_cast<uint64_t>(h);
        else return static_cast<uint64_t>(h);
    }
    // Makes the handle from a number.
    template <typename H> static H fromHandle(uint64_t h) {
        if constexpr (std::is_pointer_v<H>) return std::bit_cast<H>(static_cast<uintptr_t>(h));
        else return static_cast<H>(h);
    }
    // Wraps a Vulkan descriptor set as a bind group.
    static BindGroup group(VkDescriptorSet set) { return BindGroup{ toHandle(set) }; }
    // Wraps a Vulkan buffer as a buffer reference.
    static BufferRef buffer(VkBuffer buffer) { return BufferRef{ toHandle(buffer) }; }
    // Stage bits as Vulkan's.
    static VkShaderStageFlags stagesOf(uint32_t stages);
    // `count` descriptor sets as bind groups, for bindGroups() (at most 8).
    struct Groups {
        std::array<BindGroup, 8> groups{};
        uint32_t count = 0;
        operator std::span<const BindGroup>() const { return { groups.data(), count }; }
    };
    // Wraps Vulkan descriptor sets as groups.
    static Groups groups(const VkDescriptorSet* sets, uint32_t count) {
        Groups g;
        const uint32_t n = count < 8 ? count : 8;
        for (uint32_t i = 0; i < n; ++i) g.groups[i] = group(sets[i]);
        g.count = n;
        return g;
    }

    void bindPipeline(const Pipeline& pipeline) override;
    void bindGroups(const Pipeline& pipeline, uint32_t firstSet, std::span<const BindGroup> groups) override;
    void pushConstants(const Pipeline& pipeline, uint32_t stages, uint32_t offset, uint32_t size, const void* data) override;
    void bindVertexBuffer(uint32_t slot, BufferRef buffer, uint64_t offset) override;
    void bindIndexBuffer(BufferRef buffer, uint64_t offset, IndexType type) override;
    void draw(uint32_t vertices, uint32_t instances, uint32_t firstVertex, uint32_t firstInstance) override;
    void drawIndexed(uint32_t indices, uint32_t instances, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) override;
    void setViewport(float x, float y, float width, float height) override;
    void setScissor(int32_t x, int32_t y, uint32_t width, uint32_t height) override;
    void drawIndexedIndirect(BufferRef args, uint64_t offset, uint32_t drawCount, uint32_t stride) override;
    void bindComputePipeline(const ComputePipeline& pipeline) override;
    void bindComputeGroups(const ComputePipeline& pipeline, uint32_t firstSet, std::span<const BindGroup> groups) override;
    void pushComputeConstants(const ComputePipeline& pipeline, uint32_t offset, uint32_t size, const void* data) override;
    void dispatch(uint32_t x, uint32_t y, uint32_t z) override;
    void dispatchIndirect(BufferRef args, uint64_t offset) override;
    void barrier(uint32_t after, uint32_t before) override;
    void copyBuffer(BufferRef from, uint64_t fromOffset, BufferRef to, uint64_t toOffset, uint64_t bytes) override;
    void fillBuffer(BufferRef buffer, uint64_t offset, uint64_t bytes, uint32_t value) override;
    // What barrier() waits for and lets go, as Vulkan's stages and accesses.
    struct BarrierMasks { VkPipelineStageFlags srcStage = 0, dstStage = 0; VkAccessFlags srcAccess = 0, dstAccess = 0; };
    static BarrierMasks barrierMasks(uint32_t after, uint32_t before);

private:
    VkCommandBuffer m_cmd = VK_NULL_HANDLE;
};

} // namespace kke::rhi
