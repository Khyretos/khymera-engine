#pragma once
// Credit: see kke/LightProbes.h.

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
// Probe visibility (ENG-F01): a fifth image, RG16F, holds every probe's
// octahedral depth tile (LightProbeGrid::depthMoments) side by side, x and
// y tiles across and z slices: (dims.x * kDepthTile, dims.y * kDepthTile,
// dims.z). Sent again only when the distances changed (depthVersion).
class LightProbeTextures {
public:
    LightProbeTextures(VulkanDevice& device, const LightProbeGrid& grid);
    ~LightProbeTextures();
    LightProbeTextures(const LightProbeTextures&) = delete;
    LightProbeTextures& operator=(const LightProbeTextures&) = delete;

    VkImageView view(int channel) const { return m_views[static_cast<size_t>(channel)]; }
    // Probe visibility's depth tiles, or null when the grid has none (or they don't fit the GPU's 3D images).
    VkImageView depthView() const { return m_depthView; }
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
    VkImage m_depthImage = VK_NULL_HANDLE;
    VmaAllocation m_depthAlloc = VK_NULL_HANDLE;
    VkImageView m_depthView = VK_NULL_HANDLE;
    VkExtent3D m_depthExtent{};
    uint64_t m_depthVersion = 0; // the grid's depthVersion() the image holds
    std::vector<std::unique_ptr<Buffer>> m_depthStaging;
    void copyDepth(VkCommandBuffer cmd, Buffer& staging, bool first);
};

} // namespace kke
