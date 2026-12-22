#include "ShadowRayPass.h"
#include "QueueWait.h"

#include "ReflectionPass.h"
#include "khy/Parse.h"
#include "khy/Log.h"
#include "PipelineCache.h"
#include "RayScene.h"
#include "ShaderUtils.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdlib>
#include <vector>

namespace khy {

namespace {
// G861: a torch's shadow was a solid black cut-out (one ray per pixel to a point). The rays now go to points spread over the
// lamp's radius, so the edge fades. KHY_POINT_SHADOW_SOFT=metres (default 0.08; 0 = the old single hard ray).
float pointLampRadius() {
    static const float r = [] {
        const char* v = std::getenv("KHY_POINT_SHADOW_SOFT");
        return v && *v ? std::max(0.0f, khy::toFloat(v)) : 0.08f;
    }();
    return r;
}

struct ShadowRayPush {
    glm::mat4 invProj;
    glm::vec4 limits; // size in pixels, KHY's nearest traced distance, the farthest
    glm::vec4 point;  // the ray-shadowed point light: where, w its range (0 = none)
    glm::vec4 pointOpts; // x: how far short of it rays stop, y: the lamp's radius for soft edges (m, 0 = one hard ray)
};
static_assert(sizeof(ShadowRayPush) <= 128, "push constants: the guaranteed minimum is 128 bytes");

// engine/shaders/ray_trace.glsl's Rays block.
struct RayParams {
    glm::mat4 viewToWorld;
    glm::vec4 sunDirection; // w: the ray budget (none here)
    glm::vec4 sunColor;
    glm::vec4 ambient; // w = 1: classic
};

} // namespace

ShadowRayPass::ShadowRayPass(VulkanDevice& device, bool software) : m_device(device), m_software(software) {
    VkDevice dev = device.device();
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK(vkCreateSampler(dev, &si, nullptr, &m_nearest));

    // Ray query: depth, out, the top level, materials, params. Software: depth, out, params, then sw_rays.glsl's six buffers.
    std::vector<VkDescriptorType> types;
    if (software) {
        types = { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER };
        types.insert(types.end(), 6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER);
    } else {
        types = { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR,
                  VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER };
    }
    std::vector<VkDescriptorSetLayoutBinding> b(types.size());
    // The top level is two (task 126: RayScene::topLevels, the still part and the moving part).
    auto countOf = [](VkDescriptorType t) { return t == VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR ? 2u : 1u; };
    for (uint32_t i = 0; i < b.size(); ++i) b[i] = { i, types[i], countOf(types[i]), VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo li{};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = static_cast<uint32_t>(b.size());
    li.pBindings = b.data();
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &m_setLayout));

    VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(ShadowRayPush) };
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &m_setLayout;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &m_layout));

    constexpr uint32_t n = Renderer::kMaxFramesInFlight;
    std::vector<VkDescriptorPoolSize> sizes;
    sizes.reserve(types.size());
    for (VkDescriptorType t : types) sizes.push_back({ t, n * countOf(t) });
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
    if (const char* timing = std::getenv("KHY_SHADOW_RAY_TIMING"); timing && timing[0] == '1') {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(device.physicalDevice(), &props);
        m_timestampPeriod = props.limits.timestampPeriod;
        VkQueryPoolCreateInfo qi{};
        qi.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
        qi.queryType = VK_QUERY_TYPE_TIMESTAMP;
        qi.queryCount = 2 * n;
        VK_CHECK(vkCreateQueryPool(dev, &qi, nullptr, &m_timing));
    }
}

ShadowRayPass::~ShadowRayPass() {
    VkDevice dev = m_device.device();
    if (!m_gpuDone) waitDeviceIdle(dev);
    destroyImage();
    for (VkPipeline p : m_pipelines)
        if (p) vkDestroyPipeline(dev, p, nullptr);
    if (m_pool) vkDestroyDescriptorPool(dev, m_pool, nullptr);
    if (m_timing) vkDestroyQueryPool(dev, m_timing, nullptr);
    if (m_layout) vkDestroyPipelineLayout(dev, m_layout, nullptr);
    if (m_setLayout) vkDestroyDescriptorSetLayout(dev, m_setLayout, nullptr);
    if (m_nearest) vkDestroySampler(dev, m_nearest, nullptr);
}

VkPipeline ShadowRayPass::pipeline(bool multisampled) {
    VkPipeline& p = m_pipelines[multisampled ? 1 : 0];
    if (p) return p;
    const char* name = m_software ? (multisampled ? "shaders/shadow_rays_sw_ms.comp.spv" : "shaders/shadow_rays_sw.comp.spv")
                                  : (multisampled ? "shaders/shadow_rays_ms.comp.spv" : "shaders/shadow_rays.comp.spv");
    VkShaderModule comp = loadShaderModule(m_device, name);
    VkComputePipelineCreateInfo cp{};
    cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module = comp;
    cp.stage.pName = "main";
    cp.layout = m_layout;
    VK_CHECK(pipelinecache::createCompute(m_device.device(), &cp, &p));
    vkDestroyShaderModule(m_device.device(), comp, nullptr);
    return p;
}

void ShadowRayPass::destroyImage() {
    VkDevice dev = m_device.device();
    if (m_image.view) vkDestroyImageView(dev, m_image.view, nullptr);
    if (m_image.image) vmaDestroyImage(m_device.allocator(), m_image.image, m_image.alloc);
    m_image = Image{};
}

void ShadowRayPass::prepare(VkExtent2D sceneExtent) {
    if (m_image.image && sceneExtent.width == m_extent.width && sceneExtent.height == m_extent.height) return;
    // A resize: the frame in flight may still read the old image, so it goes to the device's deferred list.
    if (m_image.image) {
        VkDevice dev = m_device.device();
        VmaAllocator allocator = m_device.allocator();
        m_device.deferDestroy([dev, allocator, old = m_image] {
            if (old.view) vkDestroyImageView(dev, old.view, nullptr);
            if (old.image) vmaDestroyImage(allocator, old.image, old.alloc);
        });
        m_image = Image{};
    }
    m_extent = sceneExtent;
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.extent = { sceneExtent.width, sceneExtent.height, 1 };
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.format = VK_FORMAT_R16G16B16A16_SFLOAT; // sun lit, view depth, point light lit, sun traced (shadow_rays.glsl)
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VK_CHECK(vmaCreateImage(m_device.allocator(), &ii, &ai, &m_image.image, &m_image.alloc, nullptr));
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = m_image.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = ii.format;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VK_CHECK(vkCreateImageView(m_device.device(), &vi, nullptr, &m_image.view));
    m_fresh = true;
    m_ready = false;
}

void ShadowRayPass::record(VkCommandBuffer cmd, uint32_t frame, const VulkanRenderer::SceneImages& scene, const glm::mat4& view, const glm::mat4& proj,
                           const ReflectionRays& rays, const ShadowRaySettings& settings, const glm::vec4& point, float pointNear) {
    if (!scene.depth || !rays.scene || !rays.materials || !m_image.image || scene.extent.width != m_extent.width ||
        scene.extent.height != m_extent.height || rays.scene->software() != m_software) {
        m_ready = false;
        return;
    }
    const uint32_t s = frame % Renderer::kMaxFramesInFlight;
    Slot& slot = m_slots[s];
    const std::vector<RayMaterial>& materials = *rays.materials;
    const size_t count = std::max<size_t>(1, materials.size());
    if (!slot.materials || slot.materialCapacity < count) {
        slot.materialCapacity = std::max<size_t>(64, count * 2);
        slot.materials = std::make_unique<Buffer>(m_device, slot.materialCapacity * sizeof(RayMaterial), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                                  BufferMemory::Upload);
    }
    if (!materials.empty()) slot.materials->upload(materials.data(), materials.size() * sizeof(RayMaterial));
    const RayParams params{ rays.viewToWorld, glm::vec4(glm::normalize(rays.sunDirection), 0.0f), glm::vec4(rays.sunColor, rays.scene->firstPart()),
                            glm::vec4(rays.ambient, rays.classic ? 1.0f : 0.0f) };
    slot.params->upload(&params, sizeof(params));

    const auto set = m_sets[s];
    const VkDescriptorImageInfo depth{ m_nearest, scene.depth, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo out{ VK_NULL_HANDLE, m_image.view, VK_IMAGE_LAYOUT_GENERAL };
    const VkDescriptorBufferInfo pb{ slot.params->handle(), 0, VK_WHOLE_SIZE };
    std::vector<VkWriteDescriptorSet> w;
    auto write = [&](uint32_t binding, VkDescriptorType type) -> VkWriteDescriptorSet& {
        VkWriteDescriptorSet& x = w.emplace_back();
        x.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        x.dstSet = set;
        x.dstBinding = binding;
        x.descriptorCount = 1;
        x.descriptorType = type;
        return x;
    };
    w.reserve(9);
    write(0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER).pImageInfo = &depth;
    write(1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE).pImageInfo = &out;
    VkWriteDescriptorSetAccelerationStructureKHR asw{};
    std::array<VkAccelerationStructureKHR, 2> tlas{};
    std::array<VkDescriptorBufferInfo, 6> sw{};
    const VkDescriptorBufferInfo mb{ slot.materials->handle(), 0, VK_WHOLE_SIZE };
    if (m_software) {
        // sw_rays.glsl's buffers, bindings 3 to 8 (shadow_rays.glsl SW_NODES ... SW_GRID).
        const RayScene::SoftwareBuffers sb = rays.scene->softwareBuffers(s);
        const std::array<VkBuffer, 6> buffers{ sb.nodes, sb.tris, sb.dynNodes, sb.dynPrims, sb.instances, sb.grid };
        write(2, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER).pBufferInfo = &pb;
        for (uint32_t i = 0; i < 6; ++i) {
            sw[i] = { buffers[i], 0, VK_WHOLE_SIZE };
            write(3 + i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER).pBufferInfo = &sw[i];
        }
    } else {
        tlas = rays.scene->topLevels(s);
        asw.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR;
        asw.accelerationStructureCount = 2;
        asw.pAccelerationStructures = tlas.data();
        VkWriteDescriptorSet& x = write(2, VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR);
        x.descriptorCount = 2;
        x.pNext = &asw;
        write(3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER).pBufferInfo = &mb;
        write(4, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER).pBufferInfo = &pb;
    }
    vkUpdateDescriptorSets(m_device.device(), static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);

    // Before writing: the last frame's lit shaders have finished reading it.
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = 0;
    b.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    b.oldLayout = m_fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL;
    b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = m_image.image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    m_fresh = false;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline(scene.depthSamples > 1));
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_layout, 0, 1, &set, 0, nullptr);
    const ShadowRayPush push{ glm::inverse(proj),
                              glm::vec4(static_cast<float>(m_extent.width), static_cast<float>(m_extent.height), settings.khyFrom, settings.maxDistance),
                              m_software ? glm::vec4(0.0f) : point, glm::vec4(pointNear, pointLampRadius(), 0.0f, 0.0f) };
    vkCmdPushConstants(cmd, m_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
    if (m_timing) {
        readTiming(s); // this slot's last measurement: its frame is done
        vkCmdResetQueryPool(cmd, m_timing, 2 * s, 2);
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, m_timing, 2 * s);
    }
    vkCmdDispatch(cmd, (m_extent.width + 7) / 8, (m_extent.height + 7) / 8, 1);
    if (m_timing) {
        vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, m_timing, 2 * s + 1);
        m_timed[s] = true;
    }
    // Written before the next frame's lit shaders read it.
    b.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    b.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    m_viewProj = proj * view;
    m_ready = true;
}

void ShadowRayPass::readTiming(uint32_t slot) {
    if (!m_timed[slot]) return;
    m_timed[slot] = false;
    uint64_t ticks[2] = {};
    if (vkGetQueryPoolResults(m_device.device(), m_timing, 2 * slot, 2, sizeof(ticks), ticks, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS)
        return;
    m_timingSum += static_cast<double>(ticks[1] - ticks[0]) * static_cast<double>(m_timestampPeriod) * 1e-6;
    ++m_timingCount;
    m_lastMs = static_cast<float>(m_timingSum / m_timingCount); // the average so far in this window: rays.info() has a number from the first frame
    // Log every 120 frames, or every 2 seconds when the game runs slower than 60 fps.
    const auto now = std::chrono::steady_clock::now();
    if (m_timingCount == 1) m_timingStart = now;
    if (m_timingCount < 120 && now - m_timingStart < std::chrono::seconds(2)) return;
    log::get("ShadowRays")->info("shadow rays ({}): {:.3f} ms on the GPU, average of {} frames at {}x{}", m_software ? "software, compute BVH" : "ray query",
                 m_timingSum / m_timingCount, m_timingCount, m_extent.width, m_extent.height);
    m_timingSum = 0.0;
    m_timingCount = 0;
}

} // namespace khy
