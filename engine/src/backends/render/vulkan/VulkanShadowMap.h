#pragma once

#include <volk.h>
#include <vk_mem_alloc.h>
#include <glm/glm.hpp>

#include <array>
#include <cstdint>

#include "kke/ShadowMap.h"

namespace kke {

class VulkanDevice;

// The shadow map on Vulkan: a depth image (a grid of tiles), its render pass and its comparing sampler.
class VulkanShadowMap final : public ShadowMap {
public:
    explicit VulkanShadowMap(VulkanDevice& device, uint32_t resolution = 2048);
    ~VulkanShadowMap() override;

    bool setTiles(uint32_t tiles) override;
    // Starts drawing into the shadow map.
    void beginRenderPass(VkCommandBuffer cmd);
    // Ends drawing into the shadow map.
    void endRenderPass(VkCommandBuffer cmd);
    // Inside the render pass: draw into tile `tile` from here on.
    void beginTile(VkCommandBuffer cmd, uint32_t tile);

    // The Vulkan render pass.
    VkRenderPass renderPass() const { return m_renderPass; }
    // The shadow image.
    VkImageView imageView() const { return m_imageView; }
    // The shadow sampler.
    VkSampler sampler() const { return m_sampler; }

private:
    void createTarget();
    void destroyTarget();

    VulkanDevice& m_device;
    VkImage m_image = VK_NULL_HANDLE;
    VmaAllocation m_allocation = VK_NULL_HANDLE;
    VkImageView m_imageView = VK_NULL_HANDLE;
    VkFormat m_format = VK_FORMAT_D32_SFLOAT;

    VkRenderPass m_renderPass = VK_NULL_HANDLE;
    VkFramebuffer m_framebuffer = VK_NULL_HANDLE;
    VkSampler m_sampler = VK_NULL_HANDLE;
};

} // namespace kke
