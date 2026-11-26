#pragma once
// Credit: see kke/CloudNoise.h.

#include <volk.h>
#include <vk_mem_alloc.h>

#include "CloudNoiseData.h"

#include <array>
#include <cstdint>
#include <vector>

namespace kke {

class VulkanDevice;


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
