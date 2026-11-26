// Credit: see kke/CloudNoise.h.
#include "CloudPass.h"
#include "QueueWait.h"

#include "PipelineCache.h"
#include "ShaderUtils.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

namespace kke {

namespace {

struct CloudPush {
    glm::mat4 invViewProj;
    glm::mat4 prevViewProj;
};
static_assert(sizeof(CloudPush) <= 128, "push constants: the guaranteed minimum is 128 bytes");

} // namespace

CloudPass::CloudPass(VulkanDevice& device, VkDescriptorSetLayout lightingLayout) : m_device(device) {
    VkDevice dev = device.device();
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK(vkCreateSampler(dev, &si, nullptr, &m_linear));

    const std::array<VkDescriptorSetLayoutBinding, 2> b{ { { 0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
                                                           { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr } } };
    VkDescriptorSetLayoutCreateInfo li{};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = static_cast<uint32_t>(b.size());
    li.pBindings = b.data();
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &m_setLayout));

    const VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(CloudPush) };
    const std::array<VkDescriptorSetLayout, 2> sets{ lightingLayout, m_setLayout };
    VkPipelineLayoutCreateInfo pl{};
    pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl.setLayoutCount = static_cast<uint32_t>(sets.size());
    pl.pSetLayouts = sets.data();
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &range;
    VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &m_layout));

    VkShaderModule comp = loadShaderModule(device, "shaders/clouds.comp.spv");
    VkComputePipelineCreateInfo cp{};
    cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    cp.stage.module = comp;
    cp.stage.pName = "main";
    cp.layout = m_layout;
    VK_CHECK(pipelinecache::createCompute(dev, &cp, &m_pipeline));
    vkDestroyShaderModule(dev, comp, nullptr);

    const VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 4 };
    VkDescriptorPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = 2;
    pi.poolSizeCount = 1;
    pi.pPoolSizes = &size;
    VK_CHECK(vkCreateDescriptorPool(dev, &pi, nullptr, &m_pool));
    const std::array<VkDescriptorSetLayout, 2> layouts{ m_setLayout, m_setLayout };
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = m_pool;
    ai.descriptorSetCount = 2;
    ai.pSetLayouts = layouts.data();
    VK_CHECK(vkAllocateDescriptorSets(dev, &ai, m_sets.data()));
}

CloudPass::~CloudPass() {
    VkDevice dev = m_device.device();
    waitDeviceIdle(dev);
    destroyImages();
    if (m_pipeline) vkDestroyPipeline(dev, m_pipeline, nullptr);
    if (m_layout) vkDestroyPipelineLayout(dev, m_layout, nullptr);
    if (m_pool) vkDestroyDescriptorPool(dev, m_pool, nullptr);
    if (m_setLayout) vkDestroyDescriptorSetLayout(dev, m_setLayout, nullptr);
    if (m_linear) vkDestroySampler(dev, m_linear, nullptr);
}

void CloudPass::destroyImages() {
    VkDevice dev = m_device.device();
    for (Image& i : m_images) {
        if (i.view) vkDestroyImageView(dev, i.view, nullptr);
        if (i.image) vmaDestroyImage(m_device.allocator(), i.image, i.alloc);
        i = Image{};
    }
}

void CloudPass::beginFrame(const glm::uvec2& sceneSize) {
    if (sceneSize == m_sceneSize && m_images[0].image) {
        m_turn ^= 1u;
        return;
    }
    // A new size: the frame in flight may still read the old images.
    waitDeviceIdle(m_device.device());
    destroyImages();
    m_sceneSize = sceneSize;
    m_size = glm::max((sceneSize + 1u) / 2u, glm::uvec2(1u));
    for (Image& out : m_images) {
        VkImageCreateInfo ii{};
        ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.extent = { m_size.x, m_size.y, 1 };
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VK_CHECK(vmaCreateImage(m_device.allocator(), &ii, &ai, &out.image, &out.alloc, nullptr));
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = out.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = ii.format;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VK_CHECK(vkCreateImageView(m_device.device(), &vi, nullptr, &out.view));
    }
    for (uint32_t t = 0; t < 2; ++t) {
        const std::array<VkDescriptorImageInfo, 2> info{ { { VK_NULL_HANDLE, m_images[t].view, VK_IMAGE_LAYOUT_GENERAL },
                                                           { VK_NULL_HANDLE, m_images[t ^ 1u].view, VK_IMAGE_LAYOUT_GENERAL } } };
        std::array<VkWriteDescriptorSet, 2> w{};
        for (uint32_t i = 0; i < 2; ++i) {
            w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            w[i].dstSet = m_sets[t];
            w[i].dstBinding = i;
            w[i].descriptorCount = 1;
            w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            w[i].pImageInfo = &info[i];
        }
        vkUpdateDescriptorSets(m_device.device(), static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);
    }
    m_turn = 0;
    m_fresh = true;
    m_undefined = true;
}

void CloudPass::record(VkCommandBuffer cmd, VkDescriptorSet lighting, const glm::mat4& invViewProj, const glm::mat4& prevViewProj) {
    if (!m_images[0].image) return;
    auto barrier = [&](VkImage image, VkAccessFlags src, VkAccessFlags dst, VkImageLayout from) {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.srcAccessMask = src;
        b.dstAccessMask = dst;
        b.oldLayout = from;
        b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        return b;
    };
    const VkImageLayout from = m_undefined ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL;
    // Before writing this frame's image: the frames that read it (the sky) are done; the other
    // one, last frame's, was written by its dispatch (already made visible to the sky, and now to us).
    const std::array<VkImageMemoryBarrier, 2> before{ barrier(m_images[m_turn].image, 0, VK_ACCESS_SHADER_WRITE_BIT, from),
                                                      barrier(m_images[m_turn ^ 1u].image, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, from) };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0,
                         nullptr, 0, nullptr, static_cast<uint32_t>(before.size()), before.data());
    m_undefined = false;

    const CloudPush push{ invViewProj, prevViewProj };
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_pipeline);
    const std::array<VkDescriptorSet, 2> sets{ lighting, m_sets[m_turn] };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m_layout, 0, 2, sets.data(), 0, nullptr);
    vkCmdPushConstants(cmd, m_layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
    vkCmdDispatch(cmd, (m_size.x + 7) / 8, (m_size.y + 7) / 8, 1);
    m_fresh = false;

    // Written before this frame's sky reads it.
    const VkImageMemoryBarrier done = barrier(m_images[m_turn].image, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_IMAGE_LAYOUT_GENERAL);
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0,
                         nullptr, 0, nullptr, 1, &done);
}

} // namespace kke
