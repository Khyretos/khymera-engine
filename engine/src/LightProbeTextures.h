#pragma once

#include "kke/LightProbes.h"

#include <volk.h>
#include <vk_mem_alloc.h>

#include <array>

namespace kke {

class VulkanDevice;

// A kke::LightProbeGrid on the GPU (ENG-F15): three 3D images (RGBA16F, one
// per colour; xyzw = the probe's four coefficients of that colour) the lit
// shaders sample with linear filtering, so the hardware blends the eight
// nearest probes. Made once per bake (the call waits for the upload).
class LightProbeTextures {
public:
    LightProbeTextures(VulkanDevice& device, const LightProbeGrid& grid);
    ~LightProbeTextures();
    LightProbeTextures(const LightProbeTextures&) = delete;
    LightProbeTextures& operator=(const LightProbeTextures&) = delete;

    VkImageView view(int channel) const { return m_views[static_cast<size_t>(channel)]; }
    VkSampler sampler() const { return m_sampler; }

private:
    VulkanDevice& m_device;
    std::array<VkImage, 3> m_images{};
    std::array<VmaAllocation, 3> m_allocs{};
    std::array<VkImageView, 3> m_views{};
    VkSampler m_sampler = VK_NULL_HANDLE;
};

} // namespace kke
