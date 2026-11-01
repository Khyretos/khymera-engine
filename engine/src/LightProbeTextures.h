#pragma once

#include "kke/LightProbes.h"

#include <volk.h>
#include <vk_mem_alloc.h>

#include <array>
#include <memory>
#include <vector>

namespace kke {

class Buffer;
class VulkanDevice;

// A kke::LightProbeGrid on the GPU (ENG-F15): three 3D images (RGBA16F, one
// per colour; xyzw = the probe's four coefficients of that colour), and a
// fourth whose r is the probe's sun share (LightProbeGrid::sunShares), the lit
// shaders sample with linear filtering, so the hardware blends the eight
// nearest probes. Made once per bake (the call waits for the upload);
// live probes (ENG-F01) send their new light with record(), inside a frame.
class LightProbeTextures {
public:
    LightProbeTextures(VulkanDevice& device, const LightProbeGrid& grid);
    ~LightProbeTextures();
    LightProbeTextures(const LightProbeTextures&) = delete;
    LightProbeTextures& operator=(const LightProbeTextures&) = delete;

    VkImageView view(int channel) const { return m_views[static_cast<size_t>(channel)]; }
    VkSampler sampler() const { return m_sampler; }
    glm::ivec3 dims() const { return m_dims; }
    // Copies `grid` (the same dims) into the images in `cmd`, through
    // frame `frame`'s own staging buffer: no wait, and the frames in
    // flight keep reading the light they had until this copy runs.
    void record(VkCommandBuffer cmd, const LightProbeGrid& grid, uint32_t frame);

private:
    VulkanDevice& m_device;
    std::array<VkImage, 4> m_images{};
    std::array<VmaAllocation, 4> m_allocs{};
    std::array<VkImageView, 4> m_views{};
    VkSampler m_sampler = VK_NULL_HANDLE;
    glm::ivec3 m_dims{0};
    std::vector<std::unique_ptr<Buffer>> m_staging; // record(): one per frame in flight
};

} // namespace kke
