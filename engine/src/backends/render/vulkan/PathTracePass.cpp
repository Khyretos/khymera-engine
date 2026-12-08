// Credit: see khy/PathTrace.h.
#include "PathTracePass.h"

#include "PipelineCache.h"
#include "QueueWait.h"
#include "RayScene.h"
#include "ShaderUtils.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include "khy/PathTrace.h"
#include "khy/RayMaterial.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace khy {

namespace {

struct TracePush {
    glm::mat4 clipToWorld;
    glm::vec4 camera; // xyz = position, w = sample number (-1: only show the sum)
    glm::vec4 params; // bounces, sun scale, sky scale, seed
};
static_assert(sizeof(TracePush) <= 128, "push constants: the guaranteed minimum is 128 bytes");

// engine/shaders/ray_trace.glsl's Rays block (binding 7).
struct RayParams {
    glm::mat4 viewToWorld;
    glm::vec4 sunDirection;
    glm::vec4 sunColor;
    glm::vec4 ambient; // w = 1: classic
};

// The camera counts as still while its matrix changes by less than this (a float's noise, not a move).
bool sameView(const glm::mat4& a, const glm::mat4& b) {
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r)
            if (std::abs(a[c][r] - b[c][r]) > 1e-5f * std::max(1.0f, std::abs(b[c][r]))) return false;
    return true;
}

} // namespace

PathTracePass::PathTracePass(VulkanDevice& device) : m_device(device) {
    VkDevice dev = device.device();
    const std::array<VkDescriptorSetLayoutBinding, 5> b{ {
        { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
        { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
        { 4, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 2, VK_SHADER_STAGE_COMPUTE_BIT, nullptr }, // still and moving parts (task 126)
        { 5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
        { 7, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
    } };
    VkDescriptorSetLayoutCreateInfo li{};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = static_cast<uint32_t>(b.size());
    li.pBindings = b.data();
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &m_setLayout));

    VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(TracePush) };
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &m_setLayout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &m_layout));

    constexpr uint32_t n = Renderer::kMaxFramesInFlight;
    const std::array<VkDescriptorPoolSize, 4> sizes{ { { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 2 * n },
                                                      { VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR, 2 * n },
                                                      { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, n },
                                                      { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, n } } };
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
    for (Slot& slot : m_slots)
        slot.params = std::make_unique<Buffer>(m_device, sizeof(RayParams), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, BufferMemory::Upload);

    VkShaderModule comp = loadShaderModule(m_device, "shaders/path_trace.comp.spv");
    VkComputePipelineCreateInfo cp{};
    cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module = comp;
    cp.stage.pName = "main";
    cp.layout = m_layout;
    VK_CHECK(pipelinecache::createCompute(dev, &cp, &m_pipeline));
    vkDestroyShaderModule(dev, comp, nullptr);
}

PathTracePass::~PathTracePass() {
    VkDevice dev = m_device.device();
    waitDeviceIdle(dev);
    destroyImage();
    if (m_pipeline) vkDestroyPipeline(dev, m_pipeline, nullptr);
    if (m_pool) vkDestroyDescriptorPool(dev, m_pool, nullptr);
    if (m_layout) vkDestroyPipelineLayout(dev, m_layout, nullptr);
    if (m_setLayout) vkDestroyDescriptorSetLayout(dev, m_setLayout, nullptr);
}

void PathTracePass::destroyImage() {
    if (m_accumView) vkDestroyImageView(m_device.device(), m_accumView, nullptr);
    if (m_accum) vmaDestroyImage(m_device.allocator(), m_accum, m_accumAlloc);
    m_accum = VK_NULL_HANDLE;
    m_accumAlloc = VK_NULL_HANDLE;
    m_accumView = VK_NULL_HANDLE;
    m_extent = {};
}

void PathTracePass::ensureImage(VkExtent2D extent) {
    if (m_accum && extent.width == m_extent.width && extent.height == m_extent.height) return;
    if (m_accum) {
        waitDeviceIdle(m_device.device()); // a frame in flight may still use the old one
        destroyImage();
    }
    m_extent = extent;
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.extent = { extent.width, extent.height, 1 };
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.format = VK_FORMAT_R32G32B32A32_SFLOAT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VK_CHECK(vmaCreateImage(m_device.allocator(), &ii, &ai, &m_accum, &m_accumAlloc, nullptr));
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = m_accum;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = ii.format;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VK_CHECK(vkCreateImageView(m_device.device(), &vi, nullptr, &m_accumView));
    m_fresh = true;
    m_samples = 0;
}

void PathTracePass::record(VkCommandBuffer cmd, uint32_t frame, const VulkanRenderer::SceneImages& scene, const glm::mat4& view,
                           const glm::mat4& proj, const ReflectionRays& rays) {
    pathtrace::Stats stats;
    if (!m_device.rayQuery() || !rays.scene || rays.scene->software() || !rays.materials) {
        stats.available = false;
        stats.reason = "needs inline ray tracing (VK_KHR_ray_query); this device traces in software or not at all";
        pathtrace::report(stats);
        return;
    }
    if (!scene.color || !scene.colorImage || scene.extent.width == 0 || scene.extent.height == 0) return;
    ensureImage(scene.extent);

    const pathtrace::Settings settings = pathtrace::settings();
    const uint64_t generation = pathtrace::generation();
    const glm::mat4 viewProj = proj * view;
    // TAA and FSR 2 shift the projection by a fraction of a pixel every frame (proj[2][0], proj[2][1]): that is not a
    // camera move, and the paths already pick a random point of each pixel, so it is left out of the comparison.
    glm::mat4 still = proj;
    still[2][0] = 0.0f;
    still[2][1] = 0.0f;
    still = still * view;
    if (generation != m_generation || !sameView(still, m_viewProj)) {
        m_samples = 0; // something changed: start again
        m_generation = generation;
        m_viewProj = still;
    }
    const bool adding = m_samples < settings.maxSamples;

    const uint32_t slotIndex = frame % Renderer::kMaxFramesInFlight;
    Slot& slot = m_slots[slotIndex];
    const std::vector<RayMaterial>& materials = *rays.materials;
    const size_t count = std::max<size_t>(1, materials.size());
    if (!slot.materials || slot.materialCapacity < count) {
        slot.materialCapacity = std::max<size_t>(64, count * 2);
        slot.materials = std::make_unique<Buffer>(m_device, slot.materialCapacity * sizeof(RayMaterial), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                                  BufferMemory::Upload);
    }
    if (!materials.empty()) slot.materials->upload(materials.data(), materials.size() * sizeof(RayMaterial));
    const RayParams params{ rays.viewToWorld, glm::vec4(glm::normalize(rays.sunDirection), 0.0f), glm::vec4(rays.sunColor, rays.scene->firstPart()),
                            glm::vec4(rays.ambient, 1.0f) };
    slot.params->upload(&params, sizeof(params));

    const VkDescriptorSet set = m_sets[slotIndex];
    const VkDescriptorImageInfo accumInfo{ VK_NULL_HANDLE, m_accumView, VK_IMAGE_LAYOUT_GENERAL };
    const VkDescriptorImageInfo colorInfo{ VK_NULL_HANDLE, scene.color, VK_IMAGE_LAYOUT_GENERAL };
    const std::array<VkAccelerationStructureKHR, 2> tlas = rays.scene->topLevels(slotIndex);
    VkWriteDescriptorSetAccelerationStructureKHR asw{};
    asw.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
    asw.accelerationStructureCount = 2;
    asw.pAccelerationStructures = tlas.data();
    const VkDescriptorBufferInfo mb{ slot.materials->handle(), 0, VK_WHOLE_SIZE }, pb{ slot.params->handle(), 0, VK_WHOLE_SIZE };
    std::array<VkWriteDescriptorSet, 5> w{};
    const uint32_t bindings[5] = { 0, 1, 4, 5, 7 };
    for (uint32_t i = 0; i < 5; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = set;
        w[i].dstBinding = bindings[i];
        w[i].descriptorCount = 1;
    }
    w[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    w[0].pImageInfo = &accumInfo;
    w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    w[1].pImageInfo = &colorInfo;
    w[2].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
    w[2].descriptorCount = 2;
    w[2].pNext = &asw;
    w[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    w[3].pBufferInfo = &mb;
    w[4].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    w[4].pBufferInfo = &pb;
    vkUpdateDescriptorSets(m_device.device(), static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);

    // The scene's light becomes a storage image (everything before only read it), and the sum is ready for its next
    // read and write (the last frame's dispatch wrote it).
    std::array<VkImageMemoryBarrier, 2> b{};
    for (VkImageMemoryBarrier& x : b) {
        x.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        x.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        x.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        x.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        x.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        x.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    }
    b[0].image = scene.colorImage;
    b[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    b[0].oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b[1].image = m_accum;
    b[1].srcAccessMask = m_fresh ? 0 : VK_ACCESS_SHADER_WRITE_BIT;
    b[1].oldLayout = m_fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0,
                         nullptr, 0, nullptr, static_cast<uint32_t>(b.size()), b.data());
    m_fresh = false;

    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_layout, 0, 1, &set, 0, nullptr);
    TracePush push{};
    push.clipToWorld = glm::inverse(viewProj);
    push.camera = glm::vec4(glm::vec3(rays.viewToWorld[3]), adding ? static_cast<float>(m_samples) : -1.0f);
    push.params = glm::vec4(static_cast<float>(settings.bounces), settings.sunScale, settings.skyScale,
                            static_cast<float>(m_samples) * 1.618034f + 0.5f);
    vkCmdPushConstants(cmd, m_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(TracePush), &push);
    vkCmdDispatch(cmd, (scene.extent.width + 7) / 8, (scene.extent.height + 7) / 8, 1);

    // Back to what the post passes read.
    VkImageMemoryBarrier after = b[0];
    after.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    after.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    after.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    after.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0,
                         nullptr, 0, nullptr, 1, &after);

    if (adding) ++m_samples;
    stats.samples = m_samples;
    pathtrace::report(stats);
}

} // namespace khy
