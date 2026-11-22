#pragma once

#include "kke/Pipeline.h"

#include <volk.h>

#include <memory>
#include <span>
#include <string>

namespace kke {
class VulkanDevice;
}

// kke::Pipeline on Vulkan: the backend's passes make their pipelines for render passes
// and set layouts of their own, and bind them on a raw command buffer.
namespace kke::vk {

// A pipeline drawn in `pass`, with `sets` as set 0, 1, ... (instead of config.bindGroupLayouts when not empty).
std::unique_ptr<Pipeline> makePipeline(VulkanDevice& device, VkRenderPass pass, const std::string& vertPath, const std::string& fragPath,
                                       const PipelineConfig& config = {}, std::span<const VkDescriptorSetLayout> sets = {});
// The pipeline's Vulkan layout (for descriptor sets and push constants).
VkPipelineLayout layout(const Pipeline& pipeline);
// Binds it on a Vulkan command buffer.
void bind(VkCommandBuffer cmd, const Pipeline& pipeline);

} // namespace kke::vk
