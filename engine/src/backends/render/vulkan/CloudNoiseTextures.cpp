// Credit: see kke/CloudNoise.h.
#include "CloudNoiseTextures.h"

#include "Buffer.h"
#include "QueueWait.h"
#include "kke/CloudNoise.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace kke {

namespace {

// Every mip of a size^3 RGBA8 volume, back to back: each texel the mean of the eight below it.
std::vector<uint8_t> withMips(std::vector<uint8_t> level0, int size, uint32_t& levels) {
    std::vector<uint8_t> all = level0;
    std::vector<uint8_t> prev = std::move(level0);
    levels = 1;
    for (int s = size / 2; s >= 1; s /= 2) {
        const size_t n = static_cast<size_t>(s), pn = n * 2;
        std::vector<uint8_t> next(n * n * n * 4);
        for (size_t z = 0; z < n; ++z)
            for (size_t y = 0; y < n; ++y)
                for (size_t x = 0; x < n; ++x)
                    for (size_t c = 0; c < 4; ++c) {
                        unsigned sum = 0;
                        for (size_t k = 0; k < 8; ++k) {
                            const size_t px = x * 2 + (k & 1), py = y * 2 + ((k >> 1) & 1), pz = z * 2 + ((k >> 2) & 1);
                            sum += prev[((pz * pn + py) * pn + px) * 4 + c];
                        }
                        next[((z * n + y) * n + x) * 4 + c] = static_cast<uint8_t>((sum + 4) / 8);
                    }
        all.insert(all.end(), next.begin(), next.end());
        prev = std::move(next);
        ++levels;
    }
    return all;
}

} // namespace

CloudNoiseData makeCloudNoiseData() {
    CloudNoiseData d;
    d.sizes = { kCloudShapeSize, kCloudDetailSize };
    d.bytes = withMips(makeCloudShapeNoise(d.sizes[0]), d.sizes[0], d.levels[0]);
    const std::vector<uint8_t> detail = withMips(makeCloudDetailNoise(d.sizes[1]), d.sizes[1], d.levels[1]);
    d.bytes.insert(d.bytes.end(), detail.begin(), detail.end());
    return d;
}

CloudNoiseTextures::CloudNoiseTextures(VulkanDevice& device, const CloudNoiseData& data) : m_device(device) {
    VkDevice dev = device.device();
    const std::array<int, 2>& sizes = data.sizes;
    const std::array<uint32_t, 2>& levels = data.levels;
    Buffer staging(device, data.bytes.size(), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, BufferMemory::Staging);
    staging.upload(data.bytes.data(), data.bytes.size());

    VkCommandBufferAllocateInfo cai{};
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandPool = device.commandPool();
    cai.commandBufferCount = 1;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VK_CHECK(vkAllocateCommandBuffers(dev, &cai, &cmd));
    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    VK_CHECK(vkBeginCommandBuffer(cmd, &bi));

    VkDeviceSize offset = 0;
    for (size_t t = 0; t < 2; ++t) {
        const uint32_t s = static_cast<uint32_t>(sizes[t]);
        VkImageCreateInfo ii{};
        ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_3D;
        ii.extent = { s, s, s };
        ii.mipLevels = levels[t];
        ii.arrayLayers = 1;
        ii.format = VK_FORMAT_R8G8B8A8_UNORM;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VK_CHECK(vmaCreateImage(device.allocator(), &ii, &ai, &m_images[t], &m_allocs[t], nullptr));

        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = m_images[t];
        b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, levels[t], 0, 1 };
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        std::vector<VkBufferImageCopy> regions;
        for (uint32_t m = 0; m < levels[t]; ++m) {
            const uint32_t ms = std::max(s >> m, 1u);
            VkBufferImageCopy r{};
            r.bufferOffset = offset;
            r.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, m, 0, 1 };
            r.imageExtent = { ms, ms, ms };
            regions.push_back(r);
            offset += static_cast<VkDeviceSize>(ms) * ms * ms * 4;
        }
        vkCmdCopyBufferToImage(cmd, staging.handle(), m_images[t], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(regions.size()), regions.data());
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);

        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = m_images[t];
        vi.viewType = VK_IMAGE_VIEW_TYPE_3D;
        vi.format = ii.format;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, levels[t], 0, 1 };
        VK_CHECK(vkCreateImageView(dev, &vi, nullptr, &m_views[t]));
    }
    VK_CHECK(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    VK_CHECK(vkQueueSubmit(device.graphicsQueue(), 1, &submit, VK_NULL_HANDLE));
    VK_CHECK(waitQueueIdle(device.graphicsQueue()));
    vkFreeCommandBuffers(dev, device.commandPool(), 1, &cmd);

    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT; // they tile
    si.maxLod = 16.0f;
    VK_CHECK(vkCreateSampler(dev, &si, nullptr, &m_sampler));
}

CloudNoiseTextures::~CloudNoiseTextures() {
    VkDevice dev = m_device.device();
    if (m_sampler) vkDestroySampler(dev, m_sampler, nullptr);
    for (size_t t = 0; t < 2; ++t) {
        if (m_views[t]) vkDestroyImageView(dev, m_views[t], nullptr);
        if (m_images[t]) vmaDestroyImage(m_device.allocator(), m_images[t], m_allocs[t]);
    }
}

} // namespace kke
