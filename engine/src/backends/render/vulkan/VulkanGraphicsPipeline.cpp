#include <algorithm>
#include "khy/Parse.h"
#include <cstdlib>
#include "VulkanGpuDevice.h"
#include "QueueWait.h"
#include "VulkanPipelineState.h"
#include "PipelineCache.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include <vector>

namespace khy::rhi {

namespace {
bool g_hashedAlpha = false;
uint32_t g_liteBits = 0;
} // namespace

// PF10: hashed alpha testing in the model shaders (bit 8 of constant 254), set before any scene pipeline is made.
void setHashedAlphaTest(bool on) { g_hashedAlpha = on; }
void setLiteShadingBits(uint32_t bits) { g_liteBits = bits; }
static float g_maxAnisotropy = 8.0f;
void setMaxAnisotropy(float level) { g_maxAnisotropy = level; }
float maxAnisotropy() { return g_maxAnisotropy; }

namespace {
// A pipeline a frame in flight may still have bound goes to the device's deferred list (G72: a swapchain resize no longer waits for the
// GPU, so a pass that is rebuilt for the new pass used to destroy its old pipeline under the frame before).
void retirePipeline(VulkanDevice* owner, VkDevice device, VkPipeline pipeline, VkPipelineLayout layout) {
    auto destroy = [device, pipeline, layout] {
        if (pipeline) vkDestroyPipeline(device, pipeline, nullptr);
        if (layout) vkDestroyPipelineLayout(device, layout, nullptr);
    };
    if (owner) owner->deferDestroy(destroy);
    else destroy();
}
} // namespace

VulkanGraphicsPipeline::~VulkanGraphicsPipeline() { retirePipeline(m_owner, m_device, m_pipeline, m_layout); }

namespace {
class VulkanSampler final : public Sampler {
public:
    VulkanSampler(VkDevice device, VkSampler sampler) : m_device(device), m_sampler(sampler) {}
    ~VulkanSampler() override { vkDestroySampler(m_device, m_sampler, nullptr); }
    VulkanSampler(const VulkanSampler&) = delete;
    VulkanSampler& operator=(const VulkanSampler&) = delete;
    uint64_t handle() const override { return VulkanCommandList::toHandle(m_sampler); }

private:
    VkDevice m_device;
    VkSampler m_sampler;
};
} // namespace

std::unique_ptr<Sampler> VulkanGpuDevice::createSampler(const SamplerDesc& desc) {
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = desc.nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
    si.mipmapMode = desc.nearest ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR;
    const VkSamplerAddressMode mode = desc.wrap == Wrap::Clamp ? VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE : VK_SAMPLER_ADDRESS_MODE_REPEAT;
    si.addressModeU = si.addressModeV = si.addressModeW = mode;
    si.maxLod = desc.nearest ? 0.0f : VK_LOD_CLAMP_NONE;
    VkSampler sampler = VK_NULL_HANDLE;
    VK_CHECK(vkCreateSampler(m_device.device(), &si, nullptr, &sampler));
    return std::make_unique<VulkanSampler>(m_device.device(), sampler);
}

void VulkanGpuDevice::waitIdle(std::source_location where) { waitDeviceIdle(m_device.device(), where); }

uint32_t VulkanGpuDevice::maxPushConstantBytes() const {
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(m_device.physicalDevice(), &props);
    return props.limits.maxPushConstantsSize;
}

uint32_t VulkanGpuDevice::passSamples(RenderPassRef pass) const {
    return pass.handle ? static_cast<uint32_t>(m_device.renderPassSamples(VulkanCommandList::fromHandle<VkRenderPass>(pass.handle))) : 1u;
}

std::unique_ptr<GraphicsPipeline> VulkanGpuDevice::createGraphicsPipeline(const GraphicsPipelineDesc& desc) {
    VkShaderModule vertModule = VulkanShaderModule::vk(*desc.vertex);
    VkShaderModule fragModule = VulkanShaderModule::vk(*desc.fragment);

    // The fragment constants the pipeline asks for (ids 0, 1, ...), then constant id 255: this pipeline's sample count. A shader
    // that declares `layout(constant_id = 255) const int kSamples` knows how many samples a pixel has (SPIR-V has no
    // gl_NumSamples); one that does not has the entry ignored.
    std::vector<VkSpecializationMapEntry> specEntries;
    specEntries.reserve(desc.fragmentConstants.size() + 3);
    std::vector<uint32_t> specData(desc.fragmentConstants.begin(), desc.fragmentConstants.end());
    for (uint32_t i = 0; i < desc.fragmentConstants.size(); ++i) specEntries.push_back({ i, static_cast<uint32_t>(i * sizeof(uint32_t)), sizeof(uint32_t) });
    specEntries.push_back({ 255u, static_cast<uint32_t>(specData.size() * sizeof(uint32_t)), sizeof(uint32_t) });
    specData.push_back(std::max<uint32_t>(1u, static_cast<uint32_t>(desc.samples)));
    // Constant id 254: KHY_MODEL_DEBUG (bits for the model shader's speckle bisect; 0 unset).
    static const uint32_t envBits = [] { const char* e = std::getenv("KHY_MODEL_DEBUG"); return e && *e ? static_cast<uint32_t>(khy::toInt(e)) : 0u; }();
    const uint32_t debugBits = envBits | (g_hashedAlpha ? 8u : 0u);
    specEntries.push_back({ 254u, static_cast<uint32_t>(specData.size() * sizeof(uint32_t)), sizeof(uint32_t) });
    specData.push_back(debugBits);
    // Constant id 253: KHY_LITE_DEBUG (bits that leave one part of the lighting out, engine/shaders/lighting_ubo.glsl; 0 unset).
    static const uint32_t liteBits = [] { const char* e = std::getenv("KHY_LITE_DEBUG"); return e && *e ? static_cast<uint32_t>(khy::toInt(e)) : 0u; }();
    specEntries.push_back({ 253u, static_cast<uint32_t>(specData.size() * sizeof(uint32_t)), sizeof(uint32_t) });
    specData.push_back(liteBits | g_liteBits);
    VkSpecializationInfo specInfo{};
    specInfo.mapEntryCount = static_cast<uint32_t>(specEntries.size());
    specInfo.pMapEntries = specEntries.data();
    specInfo.dataSize = specData.size() * sizeof(uint32_t);
    specInfo.pData = specData.data();

    VkPipelineShaderStageCreateInfo vertStage{};
    vertStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    vertStage.stage = VK_SHADER_STAGE_VERTEX_BIT;
    vertStage.module = vertModule;
    vertStage.pName = "main";

    VkPipelineShaderStageCreateInfo fragStage{};
    fragStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    fragStage.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    fragStage.module = fragModule;
    fragStage.pName = "main";
    fragStage.pSpecializationInfo = &specInfo;

    std::vector<VkPipelineShaderStageCreateInfo> stages = { vertStage, fragStage };

    std::vector<VkVertexInputBindingDescription> bindings;
    std::vector<VkVertexInputAttributeDescription> attributes;
    VkPipelineVertexInputStateCreateInfo vertexInput{};
    vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    if (desc.useVertexInput) {
        for (const auto& b : desc.vertexBindings) {
            bindings.push_back({ b.binding, b.stride, b.perInstance ? VK_VERTEX_INPUT_RATE_INSTANCE : VK_VERTEX_INPUT_RATE_VERTEX });
        }
        for (const auto& a : desc.vertexAttributes) {
            attributes.push_back({ a.location, a.binding, rhi::vulkan::vertexFormat(a.format), a.offset });
        }
        vertexInput.vertexBindingDescriptionCount = static_cast<uint32_t>(bindings.size());
        vertexInput.pVertexBindingDescriptions = bindings.data();
        vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
        vertexInput.pVertexAttributeDescriptions = attributes.data();
    }

    VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
    inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    inputAssembly.topology = rhi::vulkan::topology(desc.topology);

    VkPipelineViewportStateCreateInfo viewportState{};
    viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    viewportState.viewportCount = 1;
    viewportState.scissorCount = 1;

    VkPipelineRasterizationStateCreateInfo rasterizer{};
    rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
    rasterizer.cullMode = rhi::vulkan::cullMode(desc.cullMode);
    rasterizer.frontFace = rhi::vulkan::frontFace(desc.frontFace);
    rasterizer.lineWidth = 1.0f;
    if (desc.depthBiasConstant != 0.0f || desc.depthBiasSlope != 0.0f) {
        rasterizer.depthBiasEnable = VK_TRUE;
        rasterizer.depthBiasConstantFactor = desc.depthBiasConstant;
        rasterizer.depthBiasSlopeFactor = desc.depthBiasSlope;
    }

    VkPipelineMultisampleStateCreateInfo multisampling{};
    multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    multisampling.rasterizationSamples = static_cast<VkSampleCountFlagBits>(desc.samples);

    VkPipelineColorBlendAttachmentState colorBlendAttachment = rhi::vulkan::colorBlendAttachment(desc);
    std::vector<VkPipelineColorBlendAttachmentState> blendStates(desc.colorAttachmentCount, colorBlendAttachment);

    VkPipelineColorBlendStateCreateInfo colorBlending{};
    colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    colorBlending.attachmentCount = static_cast<uint32_t>(blendStates.size());
    colorBlending.pAttachments = blendStates.data();

    std::vector<VkDynamicState> dynamicStates = rhi::vulkan::dynamicStates(desc);

    VkPipelineDynamicStateCreateInfo dynamicState{};
    dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
    dynamicState.pDynamicStates = dynamicStates.data();

    std::vector<VkDescriptorSetLayout> setLayouts;
    for (const BindGroupLayout* layout : desc.bindGroupLayouts) setLayouts.push_back(VulkanBindGroupLayout::vk(*layout));
    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    const VkPushConstantRange push{ VulkanCommandList::stagesOf(desc.pushConstantRange.stages), desc.pushConstantRange.offset,
                                    desc.pushConstantRange.size };
    if (push.size > 0) {
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &push;
    }
    layoutInfo.setLayoutCount = static_cast<uint32_t>(setLayouts.size());
    layoutInfo.pSetLayouts = setLayouts.empty() ? nullptr : setLayouts.data();

    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VK_CHECK(vkCreatePipelineLayout(m_device.device(), &layoutInfo, nullptr, &pipelineLayout));

    VkPipelineDepthStencilStateCreateInfo depthStencil{};
    depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
    depthStencil.depthTestEnable = desc.depthTestEnable ? VK_TRUE : VK_FALSE;
    depthStencil.depthWriteEnable = desc.depthWriteEnable ? VK_TRUE : VK_FALSE;
    depthStencil.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    if (desc.stencilTestEnable) {
        depthStencil.stencilTestEnable = VK_TRUE;
        VkStencilOpState op{};
        op.failOp = VK_STENCIL_OP_KEEP;
        op.depthFailOp = VK_STENCIL_OP_KEEP;
        op.passOp = rhi::vulkan::stencilOp(desc.stencilPassOp);
        op.compareOp = rhi::vulkan::compareOp(desc.stencilCompareOp);
        op.compareMask = op.writeMask = 0xFF; // dynamic; placeholders
        depthStencil.front = op;
        depthStencil.back = op;
    }

    VkGraphicsPipelineCreateInfo pipelineInfo{};
    pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    pipelineInfo.stageCount = static_cast<uint32_t>(stages.size());
    pipelineInfo.pStages = stages.data();
    pipelineInfo.pVertexInputState = &vertexInput;
    pipelineInfo.pInputAssemblyState = &inputAssembly;
    pipelineInfo.pViewportState = &viewportState;
    pipelineInfo.pRasterizationState = &rasterizer;
    pipelineInfo.pMultisampleState = &multisampling;
    pipelineInfo.pDepthStencilState = &depthStencil;
    pipelineInfo.pColorBlendState = &colorBlending;
    pipelineInfo.pDynamicState = &dynamicState;
    pipelineInfo.layout = pipelineLayout;
    pipelineInfo.renderPass = VulkanCommandList::fromHandle<VkRenderPass>(desc.pass.handle);
    pipelineInfo.subpass = 0;

    // KEEP, KEEP: the pipeline's 1x1, whatever the pass's shading-rate image asks (createGraphics leaves this one alone).
    VkPipelineFragmentShadingRateStateCreateInfoKHR fullRate{};
    fullRate.sType = VK_STRUCTURE_TYPE_PIPELINE_FRAGMENT_SHADING_RATE_STATE_CREATE_INFO_KHR;
    fullRate.fragmentSize = { 1, 1 };
    fullRate.combinerOps[0] = fullRate.combinerOps[1] = VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR;
    if (rhi::needsFullRate(desc) && pipelinecache::shadingRateImage()) pipelineInfo.pNext = &fullRate;

    VkPipeline pipeline = VK_NULL_HANDLE;
    VK_CHECK(pipelinecache::createGraphics(m_device.device(), &pipelineInfo, &pipeline));

    return std::make_unique<VulkanGraphicsPipeline>(m_device.device(), pipeline, pipelineLayout, &m_device);
}

VulkanComputePipeline::~VulkanComputePipeline() { retirePipeline(m_owner, m_device, m_pipeline, m_layout); }

std::unique_ptr<ComputePipeline> VulkanGpuDevice::createComputePipeline(const ComputePipelineDesc& desc) {
    if (!desc.shader) return nullptr;
    const VkDevice dev = m_device.device();
    std::vector<VkDescriptorSetLayout> sets;
    sets.reserve(desc.bindGroupLayouts.size());
    for (const BindGroupLayout* l : desc.bindGroupLayouts) sets.push_back(VulkanBindGroupLayout::vk(*l));
    const VkPushConstantRange push{ VK_SHADER_STAGE_COMPUTE_BIT, 0, desc.pushConstantSize };
    VkPipelineLayoutCreateInfo layoutInfo{};
    layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layoutInfo.setLayoutCount = static_cast<uint32_t>(sets.size());
    layoutInfo.pSetLayouts = sets.data();
    layoutInfo.pushConstantRangeCount = desc.pushConstantSize ? 1u : 0u;
    layoutInfo.pPushConstantRanges = &push;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VK_CHECK(vkCreatePipelineLayout(dev, &layoutInfo, nullptr, &layout));

    std::vector<VkSpecializationMapEntry> entries(desc.constants.size());
    for (uint32_t i = 0; i < entries.size(); ++i) entries[i] = { i, i * 4u, 4u };
    const VkSpecializationInfo spec{ static_cast<uint32_t>(entries.size()), entries.data(), desc.constants.size() * 4, desc.constants.data() };
    VkComputePipelineCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    info.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    info.stage.module = VulkanShaderModule::vk(*desc.shader);
    info.stage.pName = "main";
    info.stage.pSpecializationInfo = entries.empty() ? nullptr : &spec;
    info.layout = layout;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VK_CHECK(pipelinecache::createCompute(dev, &info, &pipeline));
    return std::make_unique<VulkanComputePipeline>(dev, pipeline, layout, &m_device);
}

} // namespace khy::rhi
