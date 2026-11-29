#include "VulkanPipeline.h"
#include "VulkanCommandList.h"

#include "khy/Pipeline.h"
#include "VulkanGpuDevice.h"

#include <algorithm>
#include <array>
#include <cassert>

namespace khy::rhi {

VkShaderStageFlags VulkanCommandList::stagesOf(uint32_t stages) {
    // Stage bits only: a VkShaderStageFlags value here (VERTEX|FRAGMENT = 0x11) would lose its fragment bit.
    assert((stages & ~uint32_t{ kVertex | kFragment | kCompute }) == 0 && "rhi::Stage bits, not VkShaderStageFlags");
    VkShaderStageFlags out = 0;
    if (stages & kVertex) out |= VK_SHADER_STAGE_VERTEX_BIT;
    if (stages & kFragment) out |= VK_SHADER_STAGE_FRAGMENT_BIT;
    if (stages & kCompute) out |= VK_SHADER_STAGE_COMPUTE_BIT;
    return out;
}

void VulkanCommandList::bindPipeline(const Pipeline& pipeline) { vk::bind(m_cmd, pipeline); }

void VulkanCommandList::bindGroups(const Pipeline& pipeline, uint32_t firstSet, std::span<const BindGroup> groups) {
    std::array<VkDescriptorSet, 8> sets{};
    const uint32_t n = static_cast<uint32_t>(std::min(groups.size(), sets.size()));
    for (uint32_t i = 0; i < n; ++i) sets[i] = fromHandle<VkDescriptorSet>(groups[i].handle);
    vkCmdBindDescriptorSets(m_cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk::layout(pipeline), firstSet, n, sets.data(), 0, nullptr);
}

void VulkanCommandList::pushConstants(const Pipeline& pipeline, uint32_t stages, uint32_t offset, uint32_t size, const void* data) {
    vkCmdPushConstants(m_cmd, vk::layout(pipeline), stagesOf(stages), offset, size, data);
}

void VulkanCommandList::bindVertexBuffer(uint32_t slot, BufferRef buffer, uint64_t offset) {
    const auto b = fromHandle<VkBuffer>(buffer.handle);
    const VkDeviceSize o = offset;
    vkCmdBindVertexBuffers(m_cmd, slot, 1, &b, &o);
}

void VulkanCommandList::bindIndexBuffer(BufferRef buffer, uint64_t offset, IndexType type) {
    vkCmdBindIndexBuffer(m_cmd, fromHandle<VkBuffer>(buffer.handle), offset, type == IndexType::U16 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);
}

void VulkanCommandList::draw(uint32_t vertices, uint32_t instances, uint32_t firstVertex, uint32_t firstInstance) {
    vkCmdDraw(m_cmd, vertices, instances, firstVertex, firstInstance);
}

void VulkanCommandList::drawIndexed(uint32_t indices, uint32_t instances, uint32_t firstIndex, int32_t vertexOffset, uint32_t firstInstance) {
    vkCmdDrawIndexed(m_cmd, indices, instances, firstIndex, vertexOffset, firstInstance);
}

void VulkanCommandList::setViewport(float x, float y, float width, float height) {
    const VkViewport v{ x, y, width, height, 0.0f, 1.0f };
    vkCmdSetViewport(m_cmd, 0, 1, &v);
}

void VulkanCommandList::setScissor(int32_t x, int32_t y, uint32_t width, uint32_t height) {
    const VkRect2D r{ { x, y }, { width, height } };
    vkCmdSetScissor(m_cmd, 0, 1, &r);
}

void VulkanCommandList::drawIndexedIndirect(BufferRef args, uint64_t offset, uint32_t drawCount, uint32_t stride) {
    vkCmdDrawIndexedIndirect(m_cmd, fromHandle<VkBuffer>(args.handle), offset, drawCount, stride);
}

void VulkanCommandList::bindComputePipeline(const ComputePipeline& pipeline) {
    vkCmdBindPipeline(m_cmd, VK_PIPELINE_BIND_POINT_COMPUTE, VulkanComputePipeline::of(pipeline).pipeline());
}

void VulkanCommandList::bindComputeGroups(const ComputePipeline& pipeline, uint32_t firstSet, std::span<const BindGroup> groups) {
    std::array<VkDescriptorSet, 8> sets{};
    const uint32_t n = static_cast<uint32_t>(std::min(groups.size(), sets.size()));
    for (uint32_t i = 0; i < n; ++i) sets[i] = fromHandle<VkDescriptorSet>(groups[i].handle);
    vkCmdBindDescriptorSets(m_cmd, VK_PIPELINE_BIND_POINT_COMPUTE, VulkanComputePipeline::of(pipeline).layout(), firstSet, n, sets.data(), 0, nullptr);
}

void VulkanCommandList::pushComputeConstants(const ComputePipeline& pipeline, uint32_t offset, uint32_t size, const void* data) {
    vkCmdPushConstants(m_cmd, VulkanComputePipeline::of(pipeline).layout(), VK_SHADER_STAGE_COMPUTE_BIT, offset, size, data);
}

void VulkanCommandList::dispatch(uint32_t x, uint32_t y, uint32_t z) { vkCmdDispatch(m_cmd, x, y, z); }

void VulkanCommandList::dispatchIndirect(BufferRef args, uint64_t offset) { vkCmdDispatchIndirect(m_cmd, fromHandle<VkBuffer>(args.handle), offset); }

VulkanCommandList::BarrierMasks VulkanCommandList::barrierMasks(uint32_t after, uint32_t before) {
    BarrierMasks m;
    if (after & kComputeWrite) { m.srcStage |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT; m.srcAccess |= VK_ACCESS_SHADER_WRITE_BIT; }
    if (after & kTransferWrite) { m.srcStage |= VK_PIPELINE_STAGE_TRANSFER_BIT; m.srcAccess |= VK_ACCESS_TRANSFER_WRITE_BIT; }
    if (after & kHostWrite) { m.srcStage |= VK_PIPELINE_STAGE_HOST_BIT; m.srcAccess |= VK_ACCESS_HOST_WRITE_BIT; }
    // Reads before a write (write after read): only the order matters, no access to make visible.
    if (after & kComputeRead) m.srcStage |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    if (after & kVertexRead) m.srcStage |= VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT;
    if (after & kFragmentRead) m.srcStage |= VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    if (after & kIndirectRead) m.srcStage |= VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT;
    if (after & kTransferRead) m.srcStage |= VK_PIPELINE_STAGE_TRANSFER_BIT;
    if (before & kComputeRead) { m.dstStage |= VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT; m.dstAccess |= VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT; }
    if (before & kVertexRead) {
        m.dstStage |= VK_PIPELINE_STAGE_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_VERTEX_SHADER_BIT;
        m.dstAccess |= VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT | VK_ACCESS_SHADER_READ_BIT;
    }
    if (before & kFragmentRead) { m.dstStage |= VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT; m.dstAccess |= VK_ACCESS_SHADER_READ_BIT; }
    if (before & kIndirectRead) { m.dstStage |= VK_PIPELINE_STAGE_DRAW_INDIRECT_BIT; m.dstAccess |= VK_ACCESS_INDIRECT_COMMAND_READ_BIT; }
    if (before & kTransferRead) { m.dstStage |= VK_PIPELINE_STAGE_TRANSFER_BIT; m.dstAccess |= VK_ACCESS_TRANSFER_READ_BIT; }
    if (before & kTransferWriteNext) { m.dstStage |= VK_PIPELINE_STAGE_TRANSFER_BIT; m.dstAccess |= VK_ACCESS_TRANSFER_WRITE_BIT; }
    if (before & kHostRead) { m.dstStage |= VK_PIPELINE_STAGE_HOST_BIT; m.dstAccess |= VK_ACCESS_HOST_READ_BIT; }
    if (!m.srcStage) m.srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    if (!m.dstStage) m.dstStage = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
    return m;
}

void VulkanCommandList::barrier(uint32_t after, uint32_t before) {
    const BarrierMasks m = barrierMasks(after, before);
    VkMemoryBarrier b{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, m.srcAccess, m.dstAccess };
    vkCmdPipelineBarrier(m_cmd, m.srcStage, m.dstStage, 0, 1, &b, 0, nullptr, 0, nullptr);
}

void VulkanCommandList::copyBuffer(BufferRef from, uint64_t fromOffset, BufferRef to, uint64_t toOffset, uint64_t bytes) {
    const VkBufferCopy region{ fromOffset, toOffset, bytes };
    vkCmdCopyBuffer(m_cmd, fromHandle<VkBuffer>(from.handle), fromHandle<VkBuffer>(to.handle), 1, &region);
}

void VulkanCommandList::fillBuffer(BufferRef buffer, uint64_t offset, uint64_t bytes, uint32_t value) {
    vkCmdFillBuffer(m_cmd, fromHandle<VkBuffer>(buffer.handle), offset, bytes, value);
}

} // namespace khy::rhi
