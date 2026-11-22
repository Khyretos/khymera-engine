#include "VulkanPipeline.h"
#include "kke/FluidSurface.h"
#include "QueueWait.h"

#include "kke/Application.h"
#include "Buffer.h"
#include "kke/Mesh.h"
#include "kke/Pipeline.h"
#include "kke/Renderer.h"

#include <vk_mem_alloc.h>
#include <volk.h>
#include "kke/DevTools.h"
#include "kke/EditorWatch.h"
#include "PipelineCache.h"
#include "ShaderUtils.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"
#include "VulkanRenderer.h"
#include "VulkanGpuDevice.h"
#include "VulkanCommandList.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace kke {

namespace {
static_assert(offsetof(FluidSurfaceRenderer::Particle, radius) == 12 && offsetof(FluidSurfaceRenderer::Particle, glow) == 28 &&
                  offsetof(FluidSurfaceRenderer::Particle, foam) == 32 && sizeof(FluidSurfaceRenderer::Particle) == 36,
              "shaders/fluid_particle.vert reads Particle as vec4 (centre, radius), vec4 (colour, glow), float foam");
struct BlurPush { glm::ivec2 dir; float projScale; float worldRadius; float depthFalloff; int32_t mode; };
struct CompositePush { glm::mat4 invProj; glm::mat4 invView; };
struct WaterPush { glm::mat4 invProj; glm::vec4 toWorld[3]; glm::vec4 deepRefract; };
static_assert(sizeof(WaterPush) == 128, "fluid_water.frag's push constants");
} // namespace

struct FluidSurfaceRenderer::Gpu {
    struct Image { VkImage image = VK_NULL_HANDLE; VmaAllocation alloc = VK_NULL_HANDLE; VkImageView view = VK_NULL_HANDLE; };
    Application* app = nullptr;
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

    void createTargets(VkExtent2D extent);
    void destroyTargets();
    Image makeImage(VkExtent2D e, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect);
    void destroyImage(Image& img);
};

FluidSurfaceRenderer::FluidSurfaceRenderer(Application& app) : m_app(app), m_gpu(std::make_unique<Gpu>()) {
    m_gpu->app = &app;
    m_gpu->device = app.device().device();
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_NEAREST; // depth must not be interpolated across silhouettes
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK(vkCreateSampler(m_gpu->device, &si, nullptr, &m_gpu->sampler));

    auto makeLayout = [&](VkDescriptorType type, VkShaderStageFlags stage, uint32_t count) {
        VkDescriptorSetLayoutBinding b[3]{};
        for (uint32_t i = 0; i < count; ++i) b[i] = { i, type, 1, stage, nullptr };
        VkDescriptorSetLayoutCreateInfo li{};
        li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        li.bindingCount = count;
        li.pBindings = b;
        VkDescriptorSetLayout layout;
        VK_CHECK(vkCreateDescriptorSetLayout(m_gpu->device, &li, nullptr, &layout));
        return layout;
    };
    m_gpu->blurLayout = makeLayout(VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_SHADER_STAGE_COMPUTE_BIT, 2);
    // Depth, colour, and clear water's thickness.
    m_gpu->sampleLayout = makeLayout(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 3);
    VkDescriptorPoolSize sizes[2] = { { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4 }, { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 } };
    VkDescriptorPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = 3;
    pi.poolSizeCount = 2;
    pi.pPoolSizes = sizes;
    VK_CHECK(vkCreateDescriptorPool(m_gpu->device, &pi, nullptr, &m_gpu->pool));
    VkDescriptorSetLayout layouts[3] = { m_gpu->blurLayout, m_gpu->blurLayout, m_gpu->sampleLayout };
    VkDescriptorSet sets[3];
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = m_gpu->pool;
    ai.descriptorSetCount = 3;
    ai.pSetLayouts = layouts;
    VK_CHECK(vkAllocateDescriptorSets(m_gpu->device, &ai, sets));
    m_gpu->blurAB = sets[0];
    m_gpu->blurBA = sets[1];
    m_gpu->sampleSet = sets[2];

    // Blur compute pipeline.
    VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(BlurPush) };
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &m_gpu->blurLayout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    VK_CHECK(vkCreatePipelineLayout(m_gpu->device, &pl, nullptr, &m_gpu->blurPipelineLayout));
    VkShaderModule comp = loadShaderModule(app.device(), "shaders/fluid_blur.comp.spv");
    VkComputePipelineCreateInfo cp{};
    cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module = comp;
    cp.stage.pName = "main";
    cp.layout = m_gpu->blurPipelineLayout;
    VK_CHECK(pipelinecache::createCompute(m_gpu->device, &cp, &m_gpu->blurPipeline));
    vkDestroyShaderModule(m_gpu->device, comp, nullptr);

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
    VK_CHECK(vkCreateRenderPass(m_gpu->device, &rp, nullptr, &m_gpu->pass));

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
    m_gpu->particlePipeline = vk::makePipeline(app.device(),  m_gpu->pass, "shaders/fluid_particle.vert.spv", "shaders/fluid_depth.frag.spv", pc);

    PipelineConfig cc;
    cc.useVertexInput = false;
    cc.cullMode = rhi::CullMode::None;
    cc.pushConstantRange = { rhi::kFragment, 0, sizeof(CompositePush) };
    const VkDescriptorSetLayout compositeSets[] = { rhi::VulkanBindGroupLayout::vk(app.lightingLayout()), m_gpu->sampleLayout };
    m_gpu->compositePipeline = vk::makePipeline(app.device(), app.vulkanRenderer().renderPass(), "shaders/sky.vert.spv",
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
    VK_CHECK(vkCreateRenderPass(m_gpu->device, &trp, nullptr, &m_gpu->thickPass));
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
    m_gpu->thickPipeline = vk::makePipeline(app.device(),  m_gpu->thickPass, "shaders/fluid_particle_wide.vert.spv", "shaders/fluid_thickness.frag.spv", tc);
    PipelineConfig wc = cc;
    wc.blendEnable = true;
    wc.premultipliedAlpha = true;
    wc.pushConstantRange = { rhi::kFragment, 0, sizeof(WaterPush) };
    // The composite's sets too (lighting, then the fluid's own pictures).
    m_gpu->waterPipeline = vk::makePipeline(app.device(), app.vulkanRenderer().renderPass(), "shaders/sky.vert.spv", "shaders/fluid_water.frag.spv", wc,
                                            compositeSets);
    if constexpr (dev::kEnabled) editor::watch::addLiquid(this);
}

FluidSurfaceRenderer::~FluidSurfaceRenderer() {
    if constexpr (dev::kEnabled) editor::watch::removeMesh(this);
    waitDeviceIdle(m_gpu->device);
    m_gpu->destroyTargets();
    m_gpu->particlePipeline.reset();
    m_gpu->compositePipeline.reset();
    m_gpu->thickPipeline.reset();
    m_gpu->waterPipeline.reset();
    if (m_gpu->blurPipeline) vkDestroyPipeline(m_gpu->device, m_gpu->blurPipeline, nullptr);
    if (m_gpu->blurPipelineLayout) vkDestroyPipelineLayout(m_gpu->device, m_gpu->blurPipelineLayout, nullptr);
    if (m_gpu->pool) vkDestroyDescriptorPool(m_gpu->device, m_gpu->pool, nullptr);
    if (m_gpu->blurLayout) vkDestroyDescriptorSetLayout(m_gpu->device, m_gpu->blurLayout, nullptr);
    if (m_gpu->sampleLayout) vkDestroyDescriptorSetLayout(m_gpu->device, m_gpu->sampleLayout, nullptr);
    if (m_gpu->pass) vkDestroyRenderPass(m_gpu->device, m_gpu->pass, nullptr);
    if (m_gpu->thickPass) vkDestroyRenderPass(m_gpu->device, m_gpu->thickPass, nullptr);
    if (m_gpu->sampler) vkDestroySampler(m_gpu->device, m_gpu->sampler, nullptr);
}

FluidSurfaceRenderer::Gpu::Image FluidSurfaceRenderer::Gpu::makeImage(VkExtent2D e, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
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
    ac.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    VK_CHECK(vmaCreateImage(app->device().allocator(), &ii, &ac, &img.image, &img.alloc, nullptr));
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = img.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange = { aspect, 0, 1, 0, 1 };
    VK_CHECK(vkCreateImageView(device, &vi, nullptr, &img.view));
    return img;
}

void FluidSurfaceRenderer::Gpu::destroyImage(Image& img) {
    if (img.view) vkDestroyImageView(device, img.view, nullptr);
    if (img.image) vmaDestroyImage(app->device().allocator(), img.image, img.alloc);
    img = {};
}

void FluidSurfaceRenderer::Gpu::destroyTargets() {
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

void FluidSurfaceRenderer::Gpu::createTargets(VkExtent2D e) {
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

void FluidSurfaceRenderer::prepass(const PrepassContext& ctx, const std::vector<Particle>& particles, size_t depthCount) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(*ctx.list);
    const VkDescriptorSet lightingSet = rhi::VulkanGpuDevice::set(ctx.lightingGroup);
    m_hasContent = false;
    if constexpr (dev::kEnabled) {
        const uint64_t tick = editor::watch::frameTick();
        if (tick != 0 && tick != m_seen.tick) {
            if (m_seen.tick == 0) editor::watch::adoptOwner(this);
            m_seen.tick = tick;
            m_seen.count = particles.size();
            m_seen.lo = glm::vec3(1e30f);
            m_seen.hi = glm::vec3(-1e30f);
            for (const Particle& p : particles) {
                m_seen.lo = glm::min(m_seen.lo, p.center - glm::vec3(p.radius));
                m_seen.hi = glm::max(m_seen.hi, p.center + glm::vec3(p.radius));
            }
            if (particles.empty()) m_seen.lo = m_seen.hi = glm::vec3(0.0f);
        }
    }
    if (particles.empty() || ctx.extent.width == 0 || ctx.extent.height == 0) return;
    if (ctx.extent.width != m_gpu->extent.width || ctx.extent.height != m_gpu->extent.height) {
        waitDeviceIdle(m_gpu->device); // resize only: descriptors and images are about to change
        m_gpu->destroyTargets();
        m_gpu->createTargets(VkExtent2D{ ctx.extent.width, ctx.extent.height });
    }
    // The particles as they are: one instance each (fluid_particle.vert).
    const uint32_t f = ctx.frameIndex;
    const uint32_t count = static_cast<uint32_t>(particles.size());
    if (m_gpu->capacity[f] < particles.size()) {
        m_gpu->capacity[f] = std::max<size_t>(particles.size() * 3 / 2, 512);
        m_gpu->buffers[f] = std::make_unique<Buffer>(m_app.device(), m_gpu->capacity[f] * sizeof(Particle), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                                                VMA_MEMORY_USAGE_CPU_TO_GPU);
    }
    m_gpu->buffers[f]->upload(particles.data(), particles.size() * sizeof(Particle));

    // 1. Spheres -> linear depth + colour.
    VkClearValue clears[3];
    clears[0].color = { { 0.0f, 0.0f, 0.0f, 0.0f } }; // 0 = no liquid here
    clears[1].color = { { 0.0f, 0.0f, 0.0f, 0.0f } };
    clears[2].depthStencil = { 1.0f, 0 };
    VkRenderPassBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    bi.renderPass = m_gpu->pass;
    bi.framebuffer = m_gpu->framebuffer;
    bi.renderArea = { { 0, 0 }, m_gpu->extent };
    bi.clearValueCount = 3;
    bi.pClearValues = clears;
    vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
    VkViewport vp{ 0.0f, 0.0f, float(m_gpu->extent.width), float(m_gpu->extent.height), 0.0f, 1.0f };
    VkRect2D sc{ { 0, 0 }, m_gpu->extent };
    vkCmdSetViewport(cmd, 0, 1, &vp);
    vkCmdSetScissor(cmd, 0, 1, &sc);
    vk::bind(cmd, *m_gpu->particlePipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk::layout(*m_gpu->particlePipeline), 0, 1, &lightingSet, 0, nullptr);
    glm::vec4 forward(-ctx.view[0][2], -ctx.view[1][2], -ctx.view[2][2], 0.0f);
    vkCmdPushConstants(cmd, vk::layout(*m_gpu->particlePipeline), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(forward), &forward);
    VkBuffer vb = m_gpu->buffers[f]->handle();
    VkDeviceSize off = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &off);
    vkCmdDraw(cmd, 6, static_cast<uint32_t>(std::min<size_t>(count, depthCount)), 0, 0);
    vkCmdEndRenderPass(cmd);

    // 1b. Clear water: how much water each pixel looks through.
    if (m_settings.clearWater) {
        VkClearValue zero{};
        bi.renderPass = m_gpu->thickPass;
        bi.framebuffer = m_gpu->thickFramebuffer;
        bi.clearValueCount = 1;
        bi.pClearValues = &zero;
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vk::bind(cmd, *m_gpu->thickPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk::layout(*m_gpu->thickPipeline), 0, 1, &lightingSet, 0, nullptr);
        const glm::vec4 params(m_settings.particleVolume, m_settings.softThickness ? 1.0f : 0.0f, 0.0f, 0.0f);
        vkCmdPushConstants(cmd, vk::layout(*m_gpu->thickPipeline), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(params), &params);
        vkCmdBindVertexBuffers(cmd, 0, 1, &vb, &off);
        vkCmdDraw(cmd, 6, count, 0, 0);
        vkCmdEndRenderPass(cmd);
    }

    // 2. Bilateral blur, z -> tmp -> z, in GENERAL layout.
    VkImageMemoryBarrier toGeneral{};
    toGeneral.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    toGeneral.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED; // fully overwritten by the first dispatch
    toGeneral.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    toGeneral.srcQueueFamilyIndex = toGeneral.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toGeneral.image = m_gpu->zTmp.image;
    toGeneral.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    toGeneral.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0,
                         0, nullptr, 0, nullptr, 1, &toGeneral);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_gpu->blurPipeline);
    const float projScale = float(m_gpu->extent.height) * std::fabs(ctx.proj[1][1]) * 0.5f;
    const uint32_t gx = (m_gpu->extent.width + 15) / 16, gy = (m_gpu->extent.height + 15) / 16;
    VkMemoryBarrier mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
    for (int it = 0; it < std::max(1, m_settings.blurIterations); ++it) {
        for (int pass = 0; pass < 2; ++pass) {
            // Alternate H-then-V and V-then-H between iterations: always
            // ending on the same direction left streaks along it.
            const bool horizontal = (pass == 0) == (it % 2 == 0);
            BlurPush bp{ horizontal ? glm::ivec2(1, 0) : glm::ivec2(0, 1), projScale, m_settings.blurWorldRadius, m_settings.depthFalloff,
                         m_settings.filter == Filter::NarrowRange ? 1 : 0 };
            VkDescriptorSet set = pass == 0 ? m_gpu->blurAB : m_gpu->blurBA;
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_gpu->blurPipelineLayout, 0, 1, &set, 0, nullptr);
            vkCmdPushConstants(cmd, m_gpu->blurPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(bp), &bp);
            vkCmdDispatch(cmd, gx, gy, 1);
            vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                                 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
        }
    }
    m_invProj = glm::inverse(ctx.proj);
    m_invView = glm::inverse(ctx.view);
    m_hasContent = true;
}

void FluidSurfaceRenderer::drawWater(const RenderContext& ctx) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(*ctx.list);
    const VkDescriptorSet lightingSet = rhi::VulkanGpuDevice::set(ctx.lightingGroup);
    if (!m_hasContent || ctx.viewCount > 1 || !m_settings.clearWater) return;
    vk::bind(cmd, *m_gpu->waterPipeline);
    VkDescriptorSet sets[2] = { lightingSet, m_gpu->sampleSet };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk::layout(*m_gpu->waterPipeline), 0, 2, sets, 0, nullptr);
    WaterPush pc{};
    pc.invProj = m_invProj;
    const glm::vec3& a = m_settings.absorption;
    for (int i = 0; i < 3; ++i) pc.toWorld[i] = glm::vec4(glm::vec3(m_invView[i]), a[i]);
    pc.deepRefract = glm::vec4(m_settings.deepColor, m_settings.refraction);
    vkCmdPushConstants(cmd, vk::layout(*m_gpu->waterPipeline), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

void FluidSurfaceRenderer::draw(const RenderContext& ctx) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(*ctx.list);
    const VkDescriptorSet lightingSet = rhi::VulkanGpuDevice::set(ctx.lightingGroup);
    // The prepass drew the whole window from the first view's camera:
    // with split screen that image fits none of the views.
    if (!m_hasContent || ctx.viewCount > 1 || m_settings.clearWater) return;
    vk::bind(cmd, *m_gpu->compositePipeline);
    VkDescriptorSet sets[2] = { lightingSet, m_gpu->sampleSet };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk::layout(*m_gpu->compositePipeline), 0, 2, sets, 0, nullptr);
    CompositePush pc{ m_invProj, m_invView };
    vkCmdPushConstants(cmd, vk::layout(*m_gpu->compositePipeline), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

} // namespace kke
