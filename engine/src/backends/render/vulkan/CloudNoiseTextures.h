#pragma once

#include <volk.h>
#include <vk_mem_alloc.h>

#include <array>
#include <cstdint>
#include <vector>

namespace kke {

class VulkanDevice;

// The two volumes with all their mips, back to back, ready to upload: the CPU half
// (about half a second on all cores), so it runs on a worker thread while a level loads.
struct CloudNoiseData {
    std::array<int, 2> sizes{};
    std::array<uint32_t, 2> levels{};
    std::vector<uint8_t> bytes; // shape's mips, then detail's
};
CloudNoiseData makeCloudNoiseData();

// kke::CloudNoise on the GPU: the shape and detail textures (RGBA8, 3D, with
// mips), sampled with linear filtering and wrapping in every direction (they
// tile). The upload waits for the copy (a few milliseconds).
class CloudNoiseTextures {
public:
    CloudNoiseTextures(VulkanDevice& device, const CloudNoiseData& data);
    ~CloudNoiseTextures();
    CloudNoiseTextures(const CloudNoiseTextures&) = delete;
    CloudNoiseTextures& operator=(const CloudNoiseTextures&) = delete;

    VkImageView shape() const { return m_views[0]; }
    VkImageView detail() const { return m_views[1]; }
    VkSampler sampler() const { return m_sampler; }

private:
    VulkanDevice& m_device;
    std::array<VkImage, 2> m_images{};
    std::array<VmaAllocation, 2> m_allocs{};
    std::array<VkImageView, 2> m_views{};
    VkSampler m_sampler = VK_NULL_HANDLE;
};

} // namespace kke
