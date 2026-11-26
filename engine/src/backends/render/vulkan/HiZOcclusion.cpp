// Credit: see kke/HiZ.h.
#include "HiZOcclusion.h"
#include "QueueWait.h"

#include "PipelineCache.h"
#include "ShaderUtils.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include <algorithm>
#include <array>
#include <bit>

namespace kke {

namespace {

struct BuildPush {
    int32_t sourceW, sourceH, targetW, targetH;
    uint32_t first;
};

VkExtent2D levelSize(VkExtent2D e, uint32_t level) { return { std::max(1u, e.width >> level), std::max(1u, e.height >> level) }; }

void imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags srcStage,
                  VkAccessFlags srcAccess, VkPipelineStageFlags dstStage, VkAccessFlags dstAccess, uint32_t baseLevel = 0,
                  uint32_t levels = VK_REMAINING_MIP_LEVELS) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { aspect, baseLevel, levels, 0, 1 };
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

} // namespace

HiZOcclusion::HiZOcclusion(VulkanDevice& device) : m_device(device) {
    VkDevice dev = device.device();
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = VK_FILTER_NEAREST;
    si.minFilter = VK_FILTER_NEAREST;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = VK_LOD_CLAMP_NONE;
    VK_CHECK(vkCreateSampler(dev, &si, nullptr, &m_sampler));

    const std::array<VkDescriptorSetLayoutBinding, 2> b{ {
        { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
        { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
    } };
    VkDescriptorSetLayoutCreateInfo li{};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = static_cast<uint32_t>(b.size());
    li.pBindings = b.data();
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &m_setLayout));
    VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(BuildPush) };
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &m_setLayout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &m_pipelineLayout));
    VkShaderModule comp = loadShaderModule(m_device, "shaders/hiz_build.comp.spv");
    VkComputePipelineCreateInfo cp{};
    cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module = comp;
    cp.stage.pName = "main";
    cp.layout = m_pipelineLayout;
    VK_CHECK(pipelinecache::createCompute(dev, &cp, &m_pipeline));
    vkDestroyShaderModule(dev, comp, nullptr);

    makePyramid({ 1, 1 }); // the stand-in
}

HiZOcclusion::~HiZOcclusion() {
    VkDevice dev = m_device.device();
    waitDeviceIdle(dev);
    destroyTarget();
    if (m_pipeline) vkDestroyPipeline(dev, m_pipeline, nullptr);
    if (m_pipelineLayout) vkDestroyPipelineLayout(dev, m_pipelineLayout, nullptr);
    if (m_setLayout) vkDestroyDescriptorSetLayout(dev, m_setLayout, nullptr);
    if (m_sampler) vkDestroySampler(dev, m_sampler, nullptr);
}

void HiZOcclusion::destroyTarget() {
    VkDevice dev = m_device.device();
    if (m_pool) vkDestroyDescriptorPool(dev, m_pool, nullptr);
    m_pool = VK_NULL_HANDLE;
    m_sets.clear();
    if (m_framebuffer) vkDestroyFramebuffer(dev, m_framebuffer, nullptr);
    if (m_depthView) vkDestroyImageView(dev, m_depthView, nullptr);
    if (m_depth) vmaDestroyImage(m_device.allocator(), m_depth, m_depthAlloc);
    for (VkImageView v : m_levelViews) vkDestroyImageView(dev, v, nullptr);
    m_levelViews.clear();
    if (m_pyramidView) vkDestroyImageView(dev, m_pyramidView, nullptr);
    if (m_pyramid) vmaDestroyImage(m_device.allocator(), m_pyramid, m_pyramidAlloc);
    m_framebuffer = VK_NULL_HANDLE;
    m_depthView = m_pyramidView = VK_NULL_HANDLE;
    m_depth = m_pyramid = VK_NULL_HANDLE;
    m_depthAlloc = m_pyramidAlloc = VK_NULL_HANDLE;
    m_levels = 0;
}

void HiZOcclusion::makePyramid(VkExtent2D extent) {
    VkDevice dev = m_device.device();
    m_levels = static_cast<uint32_t>(std::bit_width(std::max(extent.width, extent.height))); // down to 1x1
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.extent = { extent.width, extent.height, 1 };
    ii.mipLevels = m_levels;
    ii.arrayLayers = 1;
    ii.format = VK_FORMAT_R32_SFLOAT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VK_CHECK(vmaCreateImage(m_device.allocator(), &ii, &ai, &m_pyramid, &m_pyramidAlloc, nullptr));
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = m_pyramid;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R32_SFLOAT;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, m_levels, 0, 1 };
    VK_CHECK(vkCreateImageView(dev, &vi, nullptr, &m_pyramidView));
    m_needsLayout = true;
    ++m_version;
}

void HiZOcclusion::ensure(VkExtent2D extent, VkRenderPass depthPass, VkFormat depthFormat) {
    extent.width = std::max(1u, extent.width);
    extent.height = std::max(1u, extent.height);
    if (m_depth && extent.width == m_extent.width && extent.height == m_extent.height && depthPass == m_pass && depthFormat == m_depthFormat) return;
    // A resize: the frame in flight may still read the old images.
    waitDeviceIdle(m_device.device());
    destroyTarget();
    VkDevice dev = m_device.device();
    m_extent = extent;
    m_pass = depthPass;
    m_depthFormat = depthFormat;

    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.extent = { extent.width, extent.height, 1 };
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.format = depthFormat;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ii.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VK_CHECK(vmaCreateImage(m_device.allocator(), &ii, &ai, &m_depth, &m_depthAlloc, nullptr));
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = m_depth;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = depthFormat;
    vi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
    VK_CHECK(vkCreateImageView(dev, &vi, nullptr, &m_depthView));
    VkFramebufferCreateInfo fi{};
    fi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fi.renderPass = depthPass;
    fi.attachmentCount = 1;
    fi.pAttachments = &m_depthView;
    fi.width = extent.width;
    fi.height = extent.height;
    fi.layers = 1;
    VK_CHECK(vkCreateFramebuffer(dev, &fi, nullptr, &m_framebuffer));

    makePyramid(extent);
    m_levelViews.resize(m_levels);
    for (uint32_t l = 0; l < m_levels; ++l) {
        VkImageViewCreateInfo lv{};
        lv.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        lv.image = m_pyramid;
        lv.viewType = VK_IMAGE_VIEW_TYPE_2D;
        lv.format = VK_FORMAT_R32_SFLOAT;
        lv.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, l, 1, 0, 1 };
        VK_CHECK(vkCreateImageView(dev, &lv, nullptr, &m_levelViews[l]));
    }
    const std::array<VkDescriptorPoolSize, 2> sizes{ { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, m_levels }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, m_levels } } };
    VkDescriptorPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = m_levels;
    pi.poolSizeCount = static_cast<uint32_t>(sizes.size());
    pi.pPoolSizes = sizes.data();
    VK_CHECK(vkCreateDescriptorPool(dev, &pi, nullptr, &m_pool));
    std::vector<VkDescriptorSetLayout> layouts(m_levels, m_setLayout);
    VkDescriptorSetAllocateInfo sa{};
    sa.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    sa.descriptorPool = m_pool;
    sa.descriptorSetCount = m_levels;
    sa.pSetLayouts = layouts.data();
    m_sets.resize(m_levels);
    VK_CHECK(vkAllocateDescriptorSets(dev, &sa, m_sets.data()));
    for (uint32_t l = 0; l < m_levels; ++l) {
        // Level 0 reads the depth image (left SHADER_READ_ONLY by its pass), the others the level above.
        const VkDescriptorImageInfo src{ m_sampler, l == 0 ? m_depthView : m_levelViews[l - 1],
                                         l == 0 ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL };
        const VkDescriptorImageInfo dst{ VK_NULL_HANDLE, m_levelViews[l], VK_IMAGE_LAYOUT_GENERAL };
        std::array<VkWriteDescriptorSet, 2> w{};
        for (uint32_t i = 0; i < 2; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = m_sets[l];
            w[i].dstBinding = i;
            w[i].descriptorCount = 1;
        }
        w[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[0].pImageInfo = &src;
        w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        w[1].pImageInfo = &dst;
        vkUpdateDescriptorSets(dev, static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);
    }
}

void HiZOcclusion::prepare(VkCommandBuffer cmd) {
    if (!m_needsLayout) return;
    // GENERAL for good: written as storage by the build, read with texelFetch by it and by gpu_cull.comp.
    imageBarrier(cmd, m_pyramid, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0,
                 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT);
    m_needsLayout = false;
}

void HiZOcclusion::beginDepth(VkCommandBuffer cmd) {
    // The last frame's build and culling read the depth image and the pyramid: done before they are written again.
    VkMemoryBarrier mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT; // the last build's writes, before this one's
    mb.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1,
                         &mb, 0, nullptr, 0, nullptr);
    VkClearValue clear{};
    clear.depthStencil = { 1.0f, 0 };
    VkRenderPassBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    bi.renderPass = m_pass;
    bi.framebuffer = m_framebuffer;
    bi.renderArea = { { 0, 0 }, m_extent };
    bi.clearValueCount = 1;
    bi.pClearValues = &clear;
    vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
    const VkViewport viewport{ 0.0f, 0.0f, static_cast<float>(m_extent.width), static_cast<float>(m_extent.height), 0.0f, 1.0f };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    const VkRect2D scissor{ { 0, 0 }, m_extent };
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

void HiZOcclusion::endDepthAndBuild(VkCommandBuffer cmd) {
    vkCmdEndRenderPass(cmd);
    // The pass's own dependency makes the depth visible to fragment shaders; the build is a compute shader.
    VkMemoryBarrier mb{};
    mb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
    mb.srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    mb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeline);
    for (uint32_t l = 0; l < m_levels; ++l) {
        const VkExtent2D src = levelSize(m_extent, l == 0 ? 0 : l - 1), dst = levelSize(m_extent, l);
        const BuildPush pc{ static_cast<int32_t>(src.width), static_cast<int32_t>(src.height), static_cast<int32_t>(dst.width),
                            static_cast<int32_t>(dst.height), l == 0 ? 1u : 0u };
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipelineLayout, 0, 1, &m_sets[l], 0, nullptr);
        vkCmdPushConstants(cmd, m_pipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
        vkCmdDispatch(cmd, (dst.width + 7) / 8, (dst.height + 7) / 8, 1);
        // This level is the next one's source (and, after the last, gpu_cull.comp's).
        VkMemoryBarrier lb{};
        lb.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        lb.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        lb.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &lb, 0, nullptr, 0, nullptr);
    }
}

} // namespace kke
