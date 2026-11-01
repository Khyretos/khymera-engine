#pragma once

#include <volk.h>
#include <vk_mem_alloc.h>

#include <array>

namespace kke {

class VulkanDevice;

// kke::CloudNoise on the GPU: the shape and detail textures (RGBA8, 3D, with
// mips), sampled with linear filtering and wrapping in every direction (they
// tile). Made once, the first time a view draws volumetric clouds; the call
// makes the noise on every core and waits for the upload.
class CloudNoiseTextures {
public:
    explicit CloudNoiseTextures(VulkanDevice& device);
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
