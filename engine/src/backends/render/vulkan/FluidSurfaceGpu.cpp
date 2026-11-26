#include "../../../FluidSurfaceGpu.h"

#include "kke/Application.h"
#include "kke/Pipeline.h"
#include "kke/Renderer.h"
#include "Buffer.h"
#include "PipelineCache.h"
#include "QueueWait.h"
#include "ShaderUtils.h"
#include "VulkanCheck.h"
#include "VulkanCommandList.h"
#include "VulkanDevice.h"
#include "VulkanGpuDevice.h"
#include "VulkanPipeline.h"
#include "VulkanRenderer.h"

#include <vk_mem_alloc.h>
#include <volk.h>

#include <algorithm>
#include <cstddef>

namespace kke {

namespace {

// FluidSurfaceRenderer's passes on Vulkan.
class VulkanFluidGpu final : public FluidSurfaceRenderer::Gpu {
public:
    using Particle = FluidSurfaceRenderer::Particle;
    explicit VulkanFluidGpu(Application& app);
    ~VulkanFluidGpu() override;

    void resize(uint32_t width, uint32_t height) override;
    void upload(uint32_t frame, const std::vector<Particle>& particles) override;
    void drawSpheres(rhi::CommandList& list, uint32_t frame, rhi::BindGroup lighting, const glm::vec4& forward, uint32_t depthCount) override;
    void drawThickness(rhi::CommandList& list, uint32_t frame, rhi::BindGroup lighting, const glm::vec4& params, uint32_t count) override;
    void blur(rhi::CommandList& list, const std::vector<FluidBlurPush>& passes) override;
    void composite(rhi::CommandList& list, rhi::BindGroup lighting, const FluidCompositePush& push) override;
    void water(rhi::CommandList& list, rhi::BindGroup lighting, const FluidWaterPush& push) override;

private:
    struct Image { VkImage image = VK_NULL_HANDLE; VmaAllocation alloc = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; };
    void createTargets(VkExtent2D extent);
    void destroyTargets();
    Image makeImage(VkExtent2D e, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect);
    void destroyImage(Image& img);
    void beginPass(VkCommandBuffer cmd, VkRenderPass renderPass, VkFramebuffer fb, const VkClearValue* clears, uint32_t clearCount);
    void fullScreen(rhi::CommandList& list, const Pipeline& pipeline, rhi::BindGroup lighting, const void* push, uint32_t pushSize);

    Application* m_app = nullptr;
    VkDevice device = VK_NULL_HANDLE;
    VkExtent2D extent{ 0, 0 };
    Image depth, z, zTmp, color, thickness;
    VkRenderPass pass = VK_NULL_HANDLE, thickPass = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE, thickFramebuffer = VK_NULL_HANDLE;
    VkSampler sampler = VK_NULL_HANDLE;
    std::unique_ptr<Pipeline> particlePipeline, compositePipeline, thickPipeline, waterPipeline;
    // blur (compute)
    VkDescriptorSetLayout blurLayout = VK_NULL_HANDLE, sampleLayout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet blurAB = VK_NULL_HANDLE, blurBA = VK_NULL_HANDLE, sampleSet = VK_NULL_HANDLE;
    VkPipelineLayout blurPipelineLayout = VK_NULL_HANDLE;
    VkPipeline blurPipeline = VK_NULL_HANDLE;
    // particle vertices, one buffer per frame in flight
    std::unique_ptr<Buffer> buffers[Renderer::kMaxFramesInFlight];
    size_t capacity[Renderer::kMaxFramesInFlight] = {};
};

VulkanFluidGpu::VulkanFluidGpu(Application& app) : m_app(&app), device(app.device().device()) {
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_NEAREST; // depth must not be interpolated across silhouettes
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK(vkCreateSampler(device, &si, nullptr, &sampler));

    auto makeLayout = [&](VkDescriptorType type, VkShaderStageFlags stage, uint32_t count) {
        VkDescriptorSetLayoutBinding b[3]{};
        for (uint32_t i = 0; i < count; ++i) b[i] = { i, type, 1, stage, nullptr };
        VkDescriptorSetLayoutCreateInfo li{};
        li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        li.bindingCount = count;
        li.pBindings = b;
        VkDescriptorSetLayout layout;
        VK_CHECK(vkCreateDescriptorSetLayout(device, &li, nullptr, &layout));
        return layout;
    };
    blurLayout = makeLayout(VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_SHADER_STAGE_COMPUTE_BIT, 2);
    // Depth, colour, and clear water's thickness.
    sampleLayout = makeLayout(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 3);
    VkDescriptorPoolSize sizes[2] = { { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4 }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 } };
    VkDescriptorPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = 3;
    pi.poolSizeCount = 2;
    pi.pPoolSizes = sizes;
    VK_CHECK(vkCreateDescriptorPool(device, &pi, nullptr, &pool));
    VkDescriptorSetLayout layouts[3] = { blurLayout, blurLayout, sampleLayout };
    VkDescriptorSet sets[3];
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = pool;
    ai.descriptorSetCount = 3;
    ai.pSetLayouts = layouts;
    VK_CHECK(vkAllocateDescriptorSets(device, &ai, sets));
    blurAB = sets[0];
    blurBA = sets[1];
    sampleSet = sets[2];

    // Blur compute pipeline.
    VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(FluidBlurPush) };
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &blurLayout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    VK_CHECK(vkCreatePipelineLayout(device, &pl, nullptr, &blurPipelineLayout));
    VkShaderModule comp = loadShaderModule(app.device(), "shaders/fluid_blur.comp.spv");
    VkComputePipelineCreateInfo cp{};
    cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module = comp;
    cp.stage.pName = "main";
    cp.layout = blurPipelineLayout;
    VK_CHECK(pipelinecache::createCompute(device, &cp, &blurPipeline));
    vkDestroyShaderModule(device, comp, nullptr);

    // Offscreen pass: [0] linear depth R32F, [1] colour+glow RGBA8, [2] depth.
    VkAttachmentDescription att[3]{};
    att[0] = { 0, VK_FORMAT_R32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE,
               VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL };
    att[1] = { 0, VK_FORMAT_R8G8B8A8_UNORM, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE,
               VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    att[2] = { 0, VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_DONT_CARE,
               VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED,
               VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    VkAttachmentReference colorRefs[2] = { { 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }, { 1, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL } };
    VkAttachmentReference depthRef{ 2, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    VkSubpassDescription sub{};
    sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    sub.colorAttachmentCount = 2;
    sub.pColorAttachments = colorRefs;
    sub.pDepthStencilAttachment = &depthRef;
    VkSubpassDependency deps[2]{};
    // Last frame's blur/composite reads, and its depth writes (one depth
    // image for every frame in flight), finish before we overwrite.
    deps[0] = { VK_SUBPASS_EXTERNAL, 0,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,
                VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0 };
    // Our writes are visible to the blur (compute) and composite (fragment).
    deps[1] = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                VK_ACCESS_SHADER_READ_BIT, 0 };
    VkRenderPassCreateInfo rp{};
    rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rp.attachmentCount = 3;
    rp.pAttachments = att;
    rp.subpassCount = 1;
    rp.pSubpasses = &sub;
    rp.dependencyCount = 2;
    rp.pDependencies = deps;
    VK_CHECK(vkCreateRenderPass(device, &rp, nullptr, &pass));

    PipelineConfig pc;
    pc.cullMode = rhi::CullMode::None;
    pc.colorAttachmentCount = 2;
    pc.pushConstantRange = { rhi::kFragment, 0, sizeof(glm::vec4) };
    pc.bindGroupLayouts = { &app.lightingLayout() };
    // One instance a particle, read straight from the caller's Particle array.
    pc.customVertexBindings = { rhi::VertexBinding{ 0, sizeof(Particle), true } };
    pc.customVertexAttributes = { { 0, 0, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(Particle, center)) },
                                  { 1, 0, rhi::VertexFormat::Float4, static_cast<uint32_t>(offsetof(Particle, color)) },
                                  { 2, 0, rhi::VertexFormat::Float, static_cast<uint32_t>(offsetof(Particle, foam)) } };
    particlePipeline = vk::makePipeline(app.device(),  pass, "shaders/fluid_particle.vert.spv", "shaders/fluid_depth.frag.spv", pc);

    PipelineConfig cc;
    cc.useVertexInput = false;
    cc.cullMode = rhi::CullMode::None;
    cc.pushConstantRange = { rhi::kFragment, 0, sizeof(FluidCompositePush) };
    const VkDescriptorSetLayout compositeSets[] = { rhi::VulkanBindGroupLayout::vk(app.lightingLayout()), sampleLayout };
    compositePipeline = vk::makePipeline(app.device(), app.vulkanRenderer().renderPass(), "shaders/sky.vert.spv",
                                                "shaders/fluid_composite.frag.spv", cc, compositeSets);

    // Clear water: thickness pass (RG16F, every sphere added, no depth
    // test) and the see-through surface drawn in renderTranslucent.
    VkAttachmentDescription ta{ 0, VK_FORMAT_R16G16_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE,
                                VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED,
                                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkAttachmentReference tref{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription tsub{};
    tsub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    tsub.colorAttachmentCount = 1;
    tsub.pColorAttachments = &tref;
    VkSubpassDependency tdeps[2]{};
    tdeps[0] = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_SHADER_READ_BIT,
                 VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, 0 };
    tdeps[1] = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                 VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 };
    VkRenderPassCreateInfo trp{};
    trp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    trp.attachmentCount = 1;
    trp.pAttachments = &ta;
    trp.subpassCount = 1;
    trp.pSubpasses = &tsub;
    trp.dependencyCount = 2;
    trp.pDependencies = tdeps;
    VK_CHECK(vkCreateRenderPass(device, &trp, nullptr, &thickPass));
    PipelineConfig tc;
    tc.cullMode = rhi::CullMode::None;
    tc.depthTestEnable = false;
    tc.depthWriteEnable = false;
    tc.blendEnable = true;
    tc.customColorBlend = true;
    tc.srcColorBlendFactor = rhi::BlendFactor::One;
    tc.dstColorBlendFactor = rhi::BlendFactor::One;
    tc.pushConstantRange = { rhi::kFragment, 0, sizeof(glm::vec4) };
    tc.bindGroupLayouts = { &app.lightingLayout() };
    tc.customVertexBindings = pc.customVertexBindings;
    tc.customVertexAttributes = pc.customVertexAttributes;
    // Quads twice a particle's radius: room for Settings::softThickness's blobs.
    thickPipeline = vk::makePipeline(app.device(),  thickPass, "shaders/fluid_particle_wide.vert.spv", "shaders/fluid_thickness.frag.spv", tc);
    PipelineConfig wc = cc;
    wc.blendEnable = true;
    wc.premultipliedAlpha = true;
    wc.pushConstantRange = { rhi::kFragment, 0, sizeof(FluidWaterPush) };
    // The composite's sets too (lighting, then the fluid's own pictures).
    waterPipeline = vk::makePipeline(app.device(), app.vulkanRenderer().renderPass(), "shaders/sky.vert.spv", "shaders/fluid_water.frag.spv", wc,
                                            compositeSets);
}

VulkanFluidGpu::~VulkanFluidGpu() {
    waitDeviceIdle(device);
    destroyTargets();
    particlePipeline.reset();
    compositePipeline.reset();
    thickPipeline.reset();
    waterPipeline.reset();
    if (blurPipeline) vkDestroyPipeline(device, blurPipeline, nullptr);
    if (blurPipelineLayout) vkDestroyPipelineLayout(device, blurPipelineLayout, nullptr);
    if (pool) vkDestroyDescriptorPool(device, pool, nullptr);
    if (blurLayout) vkDestroyDescriptorSetLayout(device, blurLayout, nullptr);
    if (sampleLayout) vkDestroyDescriptorSetLayout(device, sampleLayout, nullptr);
    if (pass) vkDestroyRenderPass(device, pass, nullptr);
    if (thickPass) vkDestroyRenderPass(device, thickPass, nullptr);
    if (sampler) vkDestroySampler(device, sampler, nullptr);
}

VulkanFluidGpu::Image VulkanFluidGpu::makeImage(VkExtent2D e, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
    Image img;
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.format = format;
    ii.extent = { e.width, e.height, 1 };
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.usage = usage;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo ac{};
    ac.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VK_CHECK(vmaCreateImage(m_app->device().allocator(), &ii, &ac, &img.image, &img.alloc, nullptr));
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = img.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange = { aspect, 0, 1, 0, 1 };
    VK_CHECK(vkCreateImageView(device, &vi, nullptr, &img.view));
    return img;
}

void VulkanFluidGpu::destroyImage(Image& img) {
    if (img.view) vkDestroyImageView(device, img.view, nullptr);
    if (img.image) vmaDestroyImage(m_app->device().allocator(), img.image, img.alloc);
    img = {};
}

void VulkanFluidGpu::destroyTargets() {
    if (framebuffer) vkDestroyFramebuffer(device, framebuffer, nullptr);
    framebuffer = VK_NULL_HANDLE;
    if (thickFramebuffer) vkDestroyFramebuffer(device, thickFramebuffer, nullptr);
    thickFramebuffer = VK_NULL_HANDLE;
    destroyImage(thickness);
    destroyImage(depth);
    destroyImage(z);
    destroyImage(zTmp);
    destroyImage(color);
    extent = { 0, 0 };
}

void VulkanFluidGpu::createTargets(VkExtent2D e) {
    z = makeImage(e, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                    VK_IMAGE_ASPECT_COLOR_BIT);
    zTmp = makeImage(e, VK_FORMAT_R32_SFLOAT, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    color = makeImage(e, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    depth = makeImage(e, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    VkImageView views[3] = { z.view, color.view, depth.view };
    VkFramebufferCreateInfo fi{};
    fi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fi.renderPass = pass;
    fi.attachmentCount = 3;
    fi.pAttachments = views;
    fi.width = e.width;
    fi.height = e.height;
    fi.layers = 1;
    VK_CHECK(vkCreateFramebuffer(device, &fi, nullptr, &framebuffer));
    thickness = makeImage(e, VK_FORMAT_R16G16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    fi.renderPass = thickPass;
    fi.attachmentCount = 1;
    fi.pAttachments = &thickness.view;
    VK_CHECK(vkCreateFramebuffer(device, &fi, nullptr, &thickFramebuffer));
    extent = e;

    VkDescriptorImageInfo zInfo{ VK_NULL_HANDLE, z.view, VK_IMAGE_LAYOUT_GENERAL };
    VkDescriptorImageInfo tmpInfo{ VK_NULL_HANDLE, zTmp.view, VK_IMAGE_LAYOUT_GENERAL };
    VkDescriptorImageInfo zSample{ sampler, z.view, VK_IMAGE_LAYOUT_GENERAL };
    VkDescriptorImageInfo colorSample{ sampler, color.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo thickSample{ sampler, thickness.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkWriteDescriptorSet w[7]{};
    auto write = [&](int i, VkDescriptorSet set, uint32_t binding, VkDescriptorType type, const VkDescriptorImageInfo* info) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = set;
        w[i].dstBinding = binding;
        w[i].descriptorCount = 1;
        w[i].descriptorType = type;
        w[i].pImageInfo = info;
    };
    write(0, blurAB, 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &zInfo);
    write(1, blurAB, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &tmpInfo);
    write(2, blurBA, 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &tmpInfo);
    write(3, blurBA, 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, &zInfo);
    write(4, sampleSet, 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &zSample);
    write(5, sampleSet, 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &colorSample);
    write(6, sampleSet, 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, &thickSample);
    vkUpdateDescriptorSets(device, 7, w, 0, nullptr);
}

void VulkanFluidGpu::resize(uint32_t width, uint32_t height) {
    if (width == extent.width && height == extent.height) return;
    waitDeviceIdle(device); // resize only: descriptors and images are about to change
    destroyTargets();
    createTargets(VkExtent2D{ width, height });
}

void VulkanFluidGpu::upload(uint32_t f, const std::vector<Particle>& particles) {
    if (capacity[f] < particles.size()) {
        capacity[f] = std::max<size_t>(particles.size() * 3 / 2, 512);
        buffers[f] = std::make_unique<Buffer>(m_app->device(), capacity[f] * sizeof(Particle), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, BufferMemory::Upload);
    }
    buffers[f]->upload(particles.data(), particles.size() * sizeof(Particle));
}

void VulkanFluidGpu::beginPass(VkCommandBuffer cmd, VkRenderPass renderPass, VkFramebuffer fb, const VkClearValue* clears, uint32_t clearCount) {
    VkRenderPassBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    bi.renderPass = renderPass;
    bi.framebuffer = fb;
    bi.renderArea = { { 0, 0 }, extent };
    bi.clearValueCount = clearCount;
    bi.pClearValues = clears;
    vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp{ 0.0f, 0.0f, float(extent.width), float(extent.height), 0.0f, 1.0f };
    VkRect2D sc{ { 0, 0 }, extent };
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
}

void VulkanFluidGpu::drawSpheres(rhi::CommandList& list, uint32_t f, rhi::BindGroup lighting, const glm::vec4& forward, uint32_t depthCount) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    const VkDescriptorSet lightingSet = rhi::VulkanGpuDevice::set(lighting);
    VkClearValue clears[3];
    clears[0].color = { { 0.0f, 0.0f, 0.0f, 0.0f } }; // 0 = no liquid here
    clears[1].color = { { 0.0f, 0.0f, 0.0f, 0.0f } };
    clears[2].depthStencil = { 1.0f, 0 };
    beginPass(cmd, pass, framebuffer, clears, 3);
    vk::bind(cmd, *particlePipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk::layout(*particlePipeline), 0, 1, &lightingSet, 0, nullptr);
    vkCmdPushConstants(cmd, vk::layout(*particlePipeline), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(forward), &forward);
    VkBuffer vb = buffers[f]->handle();
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &off);
    vkCmdDraw(cmd, 6, depthCount, 0, 0);
    vkCmdEndRenderPass(cmd);
}

void VulkanFluidGpu::drawThickness(rhi::CommandList& list, uint32_t f, rhi::BindGroup lighting, const glm::vec4& params, uint32_t count) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    const VkDescriptorSet lightingSet = rhi::VulkanGpuDevice::set(lighting);
    VkClearValue zero{};
    beginPass(cmd, thickPass, thickFramebuffer, &zero, 1);
    vk::bind(cmd, *thickPipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk::layout(*thickPipeline), 0, 1, &lightingSet, 0, nullptr);
    vkCmdPushConstants(cmd, vk::layout(*thickPipeline), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(params), &params);
    VkBuffer vb = buffers[f]->handle();
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &off);
    vkCmdDraw(cmd, 6, count, 0, 0);
    vkCmdEndRenderPass(cmd);
}

void VulkanFluidGpu::blur(rhi::CommandList& list, const std::vector<FluidBlurPush>& passes) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    // In GENERAL layout.
    VkImageMemoryBarrier toGeneral{};
    toGeneral.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    toGeneral.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; // fully overwritten by the first dispatch
    toGeneral.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    toGeneral.srcQueueFamilyIndex = toGeneral.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toGeneral.image = zTmp.image;
    toGeneral.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    toGeneral.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0,
                         0, nullptr, 0, nullptr, 1, &toGeneral);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, blurPipeline);
    const uint32_t gx = (extent.width + 15) / 16, gy = (extent.height + 15) / 16;
    VkMemoryBarrier mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    for (size_t i = 0; i < passes.size(); ++i) {
        VkDescriptorSet set = i % 2 == 0 ? blurAB : blurBA;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, blurPipelineLayout, 0, 1, &set, 0, nullptr);
        vkCmdPushConstants(cmd, blurPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(FluidBlurPush), &passes[i]);
        vkCmdDispatch(cmd, gx, gy, 1);
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0,
                             1, &mb, 0, nullptr, 0, nullptr);
    }
}

void VulkanFluidGpu::fullScreen(rhi::CommandList& list, const Pipeline& pipeline, rhi::BindGroup lighting, const void* push, uint32_t pushSize) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    vk::bind(cmd, pipeline);
    VkDescriptorSet sets[2] = { rhi::VulkanGpuDevice::set(lighting), sampleSet };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk::layout(pipeline), 0, 2, sets, 0, nullptr);
    vkCmdPushConstants(cmd, vk::layout(pipeline), VK_SHADER_STAGE_FRAGMENT_BIT, 0, pushSize, push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

void VulkanFluidGpu::composite(rhi::CommandList& list, rhi::BindGroup lighting, const FluidCompositePush& push) {
    fullScreen(list, *compositePipeline, lighting, &push, sizeof(push));
}

void VulkanFluidGpu::water(rhi::CommandList& list, rhi::BindGroup lighting, const FluidWaterPush& push) {
    fullScreen(list, *waterPipeline, lighting, &push, sizeof(push));
}

} // namespace

std::unique_ptr<FluidSurfaceRenderer::Gpu> FluidSurfaceRenderer::Gpu::make(Application& app) { return std::make_unique<VulkanFluidGpu>(app); }

} // namespace kke
