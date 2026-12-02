#include "ShadingRatePass.h"
#include "QueueWait.h"

#include "SubmitNow.h"
#include "Buffer.h"
#include "PipelineCache.h"
#include "ShaderUtils.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

namespace khy {

namespace {

constexpr uint32_t kFlatPixels = 8192; // the flat image covers framebuffers up to this size

struct Push {
    glm::uvec4 size;   // rate image, pixels per texel
    glm::uvec4 flags;  // x: 1 foveated, 2 adaptive, 4 last frame usable, 8 stats; y = views; z = edge step, w = block step (float bits)
    glm::vec4 adapt;   // threshold, exposure, 4x allowed, gaze x
    glm::vec4 fovea;   // full radius, 2x2 radius, 4x4 past it, gaze y
    glm::vec4 views[4];
};
static_assert(sizeof(Push) == 128, "shading_rate.comp's push constants (128 bytes is all Vulkan promises)");

void imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags srcStage, VkAccessFlags srcAccess,
                  VkPipelineStageFlags dstStage, VkAccessFlags dstAccess) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

constexpr VkPipelineStageFlags kRateStage = VK_PIPELINE_STAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR;
constexpr VkAccessFlags kRateRead = VK_ACCESS_FRAGMENT_SHADING_RATE_ATTACHMENT_READ_BIT_KHR;
constexpr VkImageLayout kRateLayout = VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR;

// Clears `image` to full rate (0) and leaves it ready for a pass to read.
void clearToFullRate(VkCommandBuffer cmd, VkImage image, VkImageLayout from) {
    imageBarrier(cmd, image, from, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kRateStage, 0, VK_PIPELINE_STAGE_TRANSFER_BIT,
                 VK_ACCESS_TRANSFER_WRITE_BIT);
    const VkClearColorValue zero{};
    const VkImageSubresourceRange range{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCmdClearColorImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
    imageBarrier(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kRateLayout, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
                 kRateStage, kRateRead);
}

} // namespace

ShadingRatePass::ShadingRatePass(VulkanDevice& device) : m_device(device), m_texel(device.shadingRateTexel()) {
    VkDevice dev = device.device();
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK(vkCreateSampler(dev, &si, nullptr, &m_nearest));

    std::array<VkDescriptorSetLayoutBinding, 3> b{};
    b[0] = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    b[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    b[2] = { 2, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo li{};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = static_cast<uint32_t>(b.size());
    li.pBindings = b.data();
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &m_setLayout));

    VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(Push) };
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &m_setLayout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &m_layout));

    VkShaderModule comp = loadShaderModule(device, "shaders/shading_rate.comp.spv");
    VkComputePipelineCreateInfo cp{};
    cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module = comp;
    cp.stage.pName = "main";
    // KHY_VRS_ANALYSIS=serial: the first way of filling the image (an invocation walking a whole tile), kept to compare
    // GPU time on hardware (docs/HARDWARE_TESTS.md HW-022). Same rates.
    const char* analysis = std::getenv("KHY_VRS_ANALYSIS");
    m_serial = analysis && std::strcmp(analysis, "serial") == 0;
    const uint32_t serial = m_serial ? 1u : 0u;
    const VkSpecializationMapEntry entry{ 0, 0, sizeof(uint32_t) };
    const VkSpecializationInfo spec{ 1, &entry, sizeof(serial), &serial };
    cp.stage.pSpecializationInfo = &spec;
    cp.layout = m_layout;
    VK_CHECK(pipelinecache::createCompute(dev, &cp, &m_pipeline));
    vkDestroyShaderModule(dev, comp, nullptr);

    constexpr uint32_t n = Renderer::kMaxFramesInFlight;
    const std::array<VkDescriptorPoolSize, 3> sizes{
        { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, n }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, n }, { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, n } } };
    VkDescriptorPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = n;
    pi.poolSizeCount = static_cast<uint32_t>(sizes.size());
    pi.pPoolSizes = sizes.data();
    VK_CHECK(vkCreateDescriptorPool(dev, &pi, nullptr, &m_pool));
    std::array<VkDescriptorSetLayout, n> layouts;
    layouts.fill(m_setLayout);
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = m_pool;
    ai.descriptorSetCount = n;
    ai.pSetLayouts = layouts.data();
    VK_CHECK(vkAllocateDescriptorSets(dev, &ai, m_sets));

    // What is bound when there is nothing to read: a 1x1 black picture and a word of buffer.
    {
        VkImageCreateInfo ii{};
        ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.extent = { 1, 1, 1 };
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.format = VulkanRenderer::kSceneColorFormat;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        VmaAllocationCreateInfo aci{};
        aci.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VK_CHECK(vmaCreateImage(device.allocator(), &ii, &aci, &m_dummy, &m_dummyAlloc, nullptr));
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = m_dummy;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = ii.format;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VK_CHECK(vkCreateImageView(dev, &vi, nullptr, &m_dummyView));
        m_dummyBuffer = std::make_unique<Buffer>(device, 4, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, BufferMemory::Device);
        submitNow(device, [&](VkCommandBuffer cmd) {
            imageBarrier(cmd, m_dummy, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
            const VkClearColorValue black{};
            const VkImageSubresourceRange r{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            vkCmdClearColorImage(cmd, m_dummy, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &r);
            imageBarrier(cmd, m_dummy, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
        });
    }
}

ShadingRatePass::~ShadingRatePass() {
    VkDevice dev = m_device.device();
    waitDeviceIdle(dev);
    for (Slot& s : m_slots) destroySlot(s);
    if (m_flatView) vkDestroyImageView(dev, m_flatView, nullptr);
    if (m_flat) vmaDestroyImage(m_device.allocator(), m_flat, m_flatAlloc);
    if (m_dummyView) vkDestroyImageView(dev, m_dummyView, nullptr);
    if (m_dummy) vmaDestroyImage(m_device.allocator(), m_dummy, m_dummyAlloc);
    m_dummyBuffer.reset();
    if (m_pipeline) vkDestroyPipeline(dev, m_pipeline, nullptr);
    if (m_pool) vkDestroyDescriptorPool(dev, m_pool, nullptr);
    if (m_layout) vkDestroyPipelineLayout(dev, m_layout, nullptr);
    if (m_setLayout) vkDestroyDescriptorSetLayout(dev, m_setLayout, nullptr);
    if (m_nearest) vkDestroySampler(dev, m_nearest, nullptr);
}

void ShadingRatePass::destroySlot(Slot& s) {
    if (s.view) vkDestroyImageView(m_device.device(), s.view, nullptr);
    if (s.image) vmaDestroyImage(m_device.allocator(), s.image, s.alloc);
    s.readback.reset();
    s = Slot{};
}

void ShadingRatePass::makeImage(VkExtent2D tiles, VkImageUsageFlags usage, VkImage& image, VmaAllocation& alloc, VkImageView& view) {
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.extent = { tiles.width, tiles.height, 1 };
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.format = VK_FORMAT_R8_UINT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ii.usage = usage;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VK_CHECK(vmaCreateImage(m_device.allocator(), &ii, &ai, &image, &alloc, nullptr));
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8_UINT;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VK_CHECK(vkCreateImageView(m_device.device(), &vi, nullptr, &view));
}

VkImageView ShadingRatePass::view(uint32_t frame, VkExtent2D render) {
    Slot& s = m_slots[frame % Renderer::kMaxFramesInFlight];
    if (s.view && s.render.width == render.width && s.render.height == render.height) return s.view;
    // The old image may still be read by a frame in flight (a viewport resize, such as the editor opening a project):
    // wait for the device before it goes (G51 hardening, [theory] until the PC run).
    if (s.view || s.image) waitDeviceIdle(m_device.device());
    destroySlot(s);
    s.render = render;
    s.tiles = { std::max(1u, (render.width + m_texel.width - 1) / m_texel.width), std::max(1u, (render.height + m_texel.height - 1) / m_texel.height) };
    makeImage(s.tiles,
              VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, s.image,
              s.alloc, s.view);
    return s.view;
}

VkImageView ShadingRatePass::flatView() {
    if (m_flatView) return m_flatView;
    const VkExtent2D tiles{ kFlatPixels / m_texel.width, kFlatPixels / m_texel.height };
    makeImage(tiles, VK_IMAGE_USAGE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR | VK_IMAGE_USAGE_TRANSFER_DST_BIT, m_flat, m_flatAlloc, m_flatView);
    submitNow(m_device, [&](VkCommandBuffer cmd) { clearToFullRate(cmd, m_flat, VK_IMAGE_LAYOUT_UNDEFINED); });
    return m_flatView;
}

void ShadingRatePass::record(VkCommandBuffer cmd, uint32_t frame, const Frame& f) {
    Slot& s = m_slots[frame % Renderer::kMaxFramesInFlight];
    view(frame, f.render);
    const ShadingRateParams& p = f.params;
    if (p.mode == ShadingRateMode::Off) {
        // Full rate everywhere: a clear once, then nothing while it stays off.
        if (!s.zeroed) clearToFullRate(cmd, s.image, s.laidOut ? kRateLayout : VK_IMAGE_LAYOUT_UNDEFINED);
        s.zeroed = s.laidOut = true;
        s.statsWritten = false;
        return;
    }
    const bool foveated = p.mode == ShadingRateMode::Foveated || p.mode == ShadingRateMode::Both;
    const bool adaptive = p.mode == ShadingRateMode::Adaptive || p.mode == ShadingRateMode::Both;
    const bool lastUsable = adaptive && f.lastFrame && f.lastFrameExtent.width == f.render.width && f.lastFrameExtent.height == f.render.height;

    const size_t cells = size_t(s.tiles.width) * s.tiles.height;
    if (f.stats && s.readbackCapacity < cells) {
        // This slot's last frame is finished (its fence): its old buffer can go now.
        s.readback = std::make_unique<Buffer>(m_device, cells * sizeof(uint32_t), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, BufferMemory::Readback);
        s.readbackCapacity = cells;
    }
    const bool stats = f.stats && s.readback;

    const auto set = m_sets[frame % Renderer::kMaxFramesInFlight];
    const VkDescriptorImageInfo last{ m_nearest, lastUsable ? f.lastFrame : m_dummyView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo rates{ VK_NULL_HANDLE, s.view, VK_IMAGE_LAYOUT_GENERAL };
    const VkDescriptorBufferInfo buffer{ stats ? s.readback->handle() : m_dummyBuffer->handle(), 0, VK_WHOLE_SIZE };
    std::array<VkWriteDescriptorSet, 3> w{};
    for (uint32_t i = 0; i < 3; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = set;
        w[i].dstBinding = i;
        w[i].descriptorCount = 1;
    }
    w[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w[0].pImageInfo = &last;
    w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    w[1].pImageInfo = &rates;
    w[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    w[2].pBufferInfo = &buffer;
    vkUpdateDescriptorSets(m_device.device(), static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);

    // The last pass that read it (two frames ago) is done before it is written over; its old contents don't matter.
    imageBarrier(cmd, s.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, kRateStage | VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT);
    if (stats) {
        // Same slot two frames ago: the CPU reading it orders nothing on the GPU.
        VkMemoryBarrier again{};
        again.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        again.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        again.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 1, &again, 0, nullptr, 0, nullptr);
    }

    Push push{};
    push.size = glm::uvec4(s.tiles.width, s.tiles.height, m_texel.width, m_texel.height);
    push.flags = glm::uvec4((foveated ? 1u : 0u) | (adaptive ? 2u : 0u) | (lastUsable ? 4u : 0u) | (stats ? 8u : 0u), 1u,
                            glm::floatBitsToUint(shadingrate::edgeStep()),
                            glm::floatBitsToUint(shadingrate::blockStep())); // z: an edge's step (full rate), w: a band's
    push.adapt = glm::vec4(shadingrate::adaptiveThreshold(p.strength), f.exposure, p.strength > 0.5f ? 1.0f : 0.0f, p.gaze.x);
    const shadingrate::Fovea fov = shadingrate::fovea(p.strength);
    push.fovea = glm::vec4(fov.full, fov.half, fov.quarter ? 1.0f : 0.0f, p.gaze.y);
    push.views[0] = glm::vec4(0.0f, 0.0f, float(f.render.width), float(f.render.height));
    if (f.viewCount > 0) {
        push.flags.y = std::min<uint32_t>(f.viewCount, 4u);
        for (uint32_t i = 0; i < push.flags.y; ++i) {
            const VkRect2D& r = f.views[i];
            push.views[i] = glm::vec4(float(r.offset.x), float(r.offset.y), float(r.extent.width), float(r.extent.height));
        }
    }
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_layout, 0, 1, &set, 0, nullptr);
    vkCmdPushConstants(cmd, m_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
    if (m_serial)
        vkCmdDispatch(cmd, (s.tiles.width + 7) / 8, (s.tiles.height + 7) / 8, 1);
    else
        vkCmdDispatch(cmd, s.tiles.width, s.tiles.height, 1); // a workgroup per tile (shading_rate.comp)

    imageBarrier(cmd, s.image, VK_IMAGE_LAYOUT_GENERAL, kRateLayout, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_ACCESS_SHADER_WRITE_BIT, kRateStage,
                 kRateRead);
    if (stats) {
        VkMemoryBarrier toHost{};
        toHost.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        toHost.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        toHost.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &toHost, 0, nullptr, 0, nullptr);
    }
    s.laidOut = true;
    s.zeroed = false;
    s.statsWritten = stats;
}

const ShadingRatePass::Stats& ShadingRatePass::stats(uint32_t frame) {
    const Slot& s = m_slots[frame % Renderer::kMaxFramesInFlight];
    m_stats.valid = s.statsWritten && s.readback;
    if (!m_stats.valid) return m_stats;
    const size_t cells = size_t(s.tiles.width) * s.tiles.height;
    std::vector<uint32_t> words(cells);
    s.readback->download(words.data(), cells * sizeof(uint32_t));
    m_stats.tiles = s.tiles;
    m_stats.rates.resize(cells);
    size_t full = 0, half = 0;
    for (size_t i = 0; i < cells; ++i) {
        const uint8_t r = static_cast<uint8_t>(words[i] & 0xFu);
        m_stats.rates[i] = r;
        const uint32_t bits = shadingrate::log2Width(r) + shadingrate::log2Height(r);
        if (bits == 0) ++full;
        else if (bits <= 2) ++half;
    }
    m_stats.shaded = shadingrate::shadedFraction(m_stats.rates.data(), cells);
    m_stats.full = float(full) / float(cells);
    m_stats.half = float(half) / float(cells);
    m_stats.quarter = 1.0f - m_stats.full - m_stats.half;
    return m_stats;
}

} // namespace khy
