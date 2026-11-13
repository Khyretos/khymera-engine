#include "LightProbeTextures.h"

#include "kke/Buffer.h"
#include "kke/QueueWait.h"
#include "kke/VulkanCheck.h"
#include "kke/VulkanDevice.h"

#include <glm/gtc/packing.hpp>

#include <cstdint>
#include <vector>

namespace kke {

namespace {

// The four images back to back, as a staging buffer holds them: red, green, blue, then the sun share (in r).
std::vector<uint16_t> packHalves(const LightProbeGrid& grid) {
    const size_t count = grid.probes().size();
    std::vector<uint16_t> half(count * 4 * 4, glm::packHalf1x16(0.0f));
    const std::vector<float>& shares = grid.sunShares();
    for (size_t i = 0; i < count; ++i) {
        const LightProbeGrid::Coeffs& c = grid.probes()[i];
        for (int ch = 0; ch < 3; ++ch)
            for (int k = 0; k < 4; ++k) half[(static_cast<size_t>(ch) * count + i) * 4 + static_cast<size_t>(k)] = glm::packHalf1x16(c[static_cast<size_t>(k)][ch]);
        half[(3 * count + i) * 4] = glm::packHalf1x16(i < shares.size() ? shares[i] : 0.0f);
    }
    return half;
}

// The depth tiles as the image holds them: probe (x, y, z)'s tile at (x * tile, y * tile) of slice z, two halves a texel.
std::vector<uint16_t> packDepth(const LightProbeGrid& grid, const VkExtent3D& extent) {
    constexpr int tile = LightProbeGrid::kDepthTile;
    const glm::ivec3 dims = grid.dims();
    const std::vector<glm::vec2>& depth = grid.depthMoments();
    std::vector<uint16_t> half(static_cast<size_t>(extent.width) * extent.height * extent.depth * 2, glm::packHalf1x16(0.0f));
    for (int z = 0; z < dims.z; ++z)
        for (int y = 0; y < dims.y; ++y)
            for (int x = 0; x < dims.x; ++x) {
                const size_t probe = static_cast<size_t>(x) + static_cast<size_t>(dims.x) * (static_cast<size_t>(y) + static_cast<size_t>(dims.y) * static_cast<size_t>(z));
                const glm::vec2* src = depth.data() + probe * LightProbeGrid::kDepthTileTexels;
                for (int ty = 0; ty < tile; ++ty)
                    for (int tx = 0; tx < tile; ++tx) {
                        const size_t texel = (static_cast<size_t>(z) * extent.height + static_cast<size_t>(y * tile + ty)) * extent.width + static_cast<size_t>(x * tile + tx);
                        const glm::vec2 m = src[ty * tile + tx];
                        half[texel * 2] = glm::packHalf1x16(m.x);
                        half[texel * 2 + 1] = glm::packHalf1x16(m.y);
                    }
            }
    return half;
}

} // namespace

LightProbeTextures::LightProbeTextures(VulkanDevice& device, const LightProbeGrid& grid) : m_device(device), m_dims(grid.dims()) {
    VkDevice dev = device.device();
    const glm::ivec3 dims = grid.dims();
    const size_t count = grid.probes().size();
    const std::vector<uint16_t> half = packHalves(grid);
    Buffer staging(device, half.size() * sizeof(uint16_t), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
    staging.upload(half.data(), half.size() * sizeof(uint16_t));

    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_3D;
    ii.extent = { static_cast<uint32_t>(dims.x), static_cast<uint32_t>(dims.y), static_cast<uint32_t>(dims.z) };
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.format = VK_FORMAT_R16G16B16A16_SFLOAT;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ii.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_GPU_ONLY;
    for (int ch = 0; ch < 4; ++ch) VK_CHECK(vmaCreateImage(device.allocator(), &ii, &ai, &m_images[static_cast<size_t>(ch)], &m_allocs[static_cast<size_t>(ch)], nullptr));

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
    for (int ch = 0; ch < 4; ++ch) {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = m_images[static_cast<size_t>(ch)];
        b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        b.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        VkBufferImageCopy region{};
        region.bufferOffset = static_cast<VkDeviceSize>(ch) * count * 4 * sizeof(uint16_t);
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = ii.extent;
        vkCmdCopyBufferToImage(cmd, staging.handle(), b.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    }
    VK_CHECK(vkEndCommandBuffer(cmd));
    VkSubmitInfo submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &cmd;
    VK_CHECK(vkQueueSubmit(device.graphicsQueue(), 1, &submit, VK_NULL_HANDLE));
    VK_CHECK(waitQueueIdle(device.graphicsQueue()));
    vkFreeCommandBuffers(dev, device.commandPool(), 1, &cmd);

    for (int ch = 0; ch < 4; ++ch) {
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = m_images[static_cast<size_t>(ch)];
        vi.viewType = VK_IMAGE_VIEW_TYPE_3D;
        vi.format = ii.format;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VK_CHECK(vkCreateImageView(dev, &vi, nullptr, &m_views[static_cast<size_t>(ch)]));
    }
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = si.minFilter = VK_FILTER_LINEAR; // the eight nearest probes, blended
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK(vkCreateSampler(dev, &si, nullptr, &m_sampler));

    // Probe visibility's depth tiles, where the grid has them and they fit this GPU's 3D images.
    if (grid.hasVisibility()) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(device.physicalDevice(), &props);
        const uint32_t w = static_cast<uint32_t>(dims.x * LightProbeGrid::kDepthTile), h = static_cast<uint32_t>(dims.y * LightProbeGrid::kDepthTile);
        const uint32_t limit = props.limits.maxImageDimension3D;
        if (w <= limit && h <= limit && static_cast<uint32_t>(dims.z) <= limit) {
            m_depthExtent = { w, h, static_cast<uint32_t>(dims.z) };
            VkImageCreateInfo di = ii;
            di.extent = m_depthExtent;
            di.format = VK_FORMAT_R16G16_SFLOAT;
            VK_CHECK(vmaCreateImage(device.allocator(), &di, &ai, &m_depthImage, &m_depthAlloc, nullptr));
            const std::vector<uint16_t> packed = packDepth(grid, m_depthExtent);
            Buffer depthStaging(device, packed.size() * sizeof(uint16_t), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
            depthStaging.upload(packed.data(), packed.size() * sizeof(uint16_t));
            VkCommandBuffer dc = VK_NULL_HANDLE;
            VK_CHECK(vkAllocateCommandBuffers(dev, &cai, &dc));
            VK_CHECK(vkBeginCommandBuffer(dc, &bi));
            copyDepth(dc, depthStaging, true);
            VK_CHECK(vkEndCommandBuffer(dc));
            submit.pCommandBuffers = &dc;
            VK_CHECK(vkQueueSubmit(device.graphicsQueue(), 1, &submit, VK_NULL_HANDLE));
            VK_CHECK(waitQueueIdle(device.graphicsQueue()));
            vkFreeCommandBuffers(dev, device.commandPool(), 1, &dc);
            VkImageViewCreateInfo vi{};
            vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            vi.image = m_depthImage;
            vi.viewType = VK_IMAGE_VIEW_TYPE_3D;
            vi.format = di.format;
            vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
            VK_CHECK(vkCreateImageView(dev, &vi, nullptr, &m_depthView));
            m_depthVersion = grid.depthVersion();
        }
    }
}

// The depth tiles from `staging` (already filled) into the image; `first`: it holds nothing yet (UNDEFINED).
void LightProbeTextures::copyDepth(VkCommandBuffer cmd, Buffer& staging, bool first) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = m_depthImage;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    b.oldLayout = first ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcAccessMask = first ? 0 : VK_ACCESS_SHADER_READ_BIT;
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    const VkPipelineStageFlags readers = VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    vkCmdPipelineBarrier(cmd, first ? VkPipelineStageFlags(VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT) : readers, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    VkBufferImageCopy region{};
    region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    region.imageExtent = m_depthExtent;
    vkCmdCopyBufferToImage(cmd, staging.handle(), m_depthImage, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, readers, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void LightProbeTextures::record(VkCommandBuffer cmd, const LightProbeGrid& grid, uint32_t frame) {
    if (grid.dims() != m_dims) return;
    const size_t count = grid.probes().size();
    const std::vector<uint16_t> half = packHalves(grid);
    if (m_staging.size() <= frame) m_staging.resize(frame + 1);
    std::unique_ptr<Buffer>& staging = m_staging[frame];
    if (!staging) staging = std::make_unique<Buffer>(m_device, half.size() * sizeof(uint16_t), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
    staging->upload(half.data(), half.size() * sizeof(uint16_t));
    for (int ch = 0; ch < 4; ++ch) {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = m_images[static_cast<size_t>(ch)];
        b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        // After every earlier frame's reads (the lit passes and compute that sample it).
        b.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        VkBufferImageCopy region{};
        region.bufferOffset = static_cast<VkDeviceSize>(ch) * count * 4 * sizeof(uint16_t);
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { static_cast<uint32_t>(m_dims.x), static_cast<uint32_t>(m_dims.y), static_cast<uint32_t>(m_dims.z) };
        vkCmdCopyBufferToImage(cmd, staging->handle(), b.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_VERTEX_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr,
                             0, nullptr, 1, &b);
    }
    // The distances only when they changed (they follow the geometry, not the light).
    if (m_depthImage && grid.hasVisibility() && grid.depthVersion() != m_depthVersion) {
        const std::vector<uint16_t> packed = packDepth(grid, m_depthExtent);
        if (m_depthStaging.size() <= frame) m_depthStaging.resize(frame + 1);
        std::unique_ptr<Buffer>& ds = m_depthStaging[frame];
        if (!ds) ds = std::make_unique<Buffer>(m_device, packed.size() * sizeof(uint16_t), VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VMA_MEMORY_USAGE_CPU_ONLY);
        ds->upload(packed.data(), packed.size() * sizeof(uint16_t));
        copyDepth(cmd, *ds, false);
        m_depthVersion = grid.depthVersion();
    }
}

LightProbeTextures::~LightProbeTextures() {
    VkDevice dev = m_device.device();
    if (m_depthView) vkDestroyImageView(dev, m_depthView, nullptr);
    if (m_depthImage) vmaDestroyImage(m_device.allocator(), m_depthImage, m_depthAlloc);
    if (m_sampler) vkDestroySampler(dev, m_sampler, nullptr);
    for (int ch = 0; ch < 4; ++ch) {
        if (m_views[static_cast<size_t>(ch)]) vkDestroyImageView(dev, m_views[static_cast<size_t>(ch)], nullptr);
        if (m_images[static_cast<size_t>(ch)]) vmaDestroyImage(m_device.allocator(), m_images[static_cast<size_t>(ch)], m_allocs[static_cast<size_t>(ch)]);
    }
}

} // namespace kke
