#include "VulkanPipeline.h"
#include "VulkanGpuDevice.h"
#include "VulkanCommandList.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include <stdexcept>

namespace khy::rhi {

VulkanShaderModule::VulkanShaderModule(VkDevice device, std::span<const uint32_t> spirv) : m_device(device) {
    VkShaderModuleCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    createInfo.codeSize = static_cast<uint32_t>(spirv.size() * 4);
    createInfo.pCode = spirv.data();

    VK_CHECK(vkCreateShaderModule(device, &createInfo, nullptr, &m_module));
}

VulkanShaderModule::~VulkanShaderModule() {
    if (m_module != VK_NULL_HANDLE) {
        vkDestroyShaderModule(m_device, m_module, nullptr);
    }
}

std::unique_ptr<ShaderModule> VulkanGpuDevice::createShaderModule(std::span<const uint32_t> spirv) {
    return std::make_unique<VulkanShaderModule>(m_device.device(), spirv);
}

} // namespace khy::rhi

namespace khy::vk {

std::unique_ptr<Pipeline> makePipeline(VulkanDevice& device, VkRenderPass pass, const std::string& vertPath, const std::string& fragPath,
                                       const PipelineConfig& config, std::span<const VkDescriptorSetLayout> sets) {
    rhi::VulkanGpuDevice gpu(device);
    std::vector<std::unique_ptr<rhi::VulkanBindGroupLayout>> owned;
    PipelineConfig c = config;
    if (!sets.empty()) {
        c.bindGroupLayouts.clear();
        for (VkDescriptorSetLayout l : sets) {
            owned.push_back(rhi::VulkanBindGroupLayout::borrowed(l));
            c.bindGroupLayouts.push_back(owned.back().get());
        }
    }
    return std::make_unique<Pipeline>(gpu, rhi::RenderPassRef{ rhi::VulkanCommandList::toHandle(pass) }, vertPath, fragPath, c);
}

VkPipelineLayout layout(const Pipeline& pipeline) { return static_cast<const rhi::VulkanGraphicsPipeline&>(pipeline.gpu()).layout(); }

void bind(VkCommandBuffer cmd, const Pipeline& pipeline) {
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, static_cast<const rhi::VulkanGraphicsPipeline&>(pipeline.gpu()).pipeline());
}

} // namespace khy::vk
