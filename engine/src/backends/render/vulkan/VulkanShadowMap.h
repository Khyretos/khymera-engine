#pragma once
// Credit: see khy/ShadowMap.h.

#include <volk.h>
#include <vk_mem_alloc.h>
#include <glm/glm.hpp>

#include <array>
#include <cstdint>

#include "khy/ShadowMap.h"

namespace khy {

class VulkanDevice;

// The shadow map on Vulkan: a depth image (a grid of tiles), its render pass and its comparing sampler.
class VulkanShadowMap final : public ShadowMap {
public:
    explicit VulkanShadowMap(VulkanDevice& device, uint32_t resolution = 2048);
    ~VulkanShadowMap() override;

    bool setTiles(uint32_t tiles) override;
    // Starts drawing into the shadow map. keep: the tiles not drawn again this frame keep last frame's
    // depth (cached cascades, PF8); the tiles that are drawn are cleared by clearTile first.
    void beginRenderPass(VkCommandBuffer cmd, bool keep = false);
    // Inside a keep pass: clears tile `tile` to the far depth before it is drawn again.
    void clearTile(VkCommandBuffer cmd, uint32_t tile);
    // True when the image holds depth from an earlier frame (false after it was made again).
    bool holdsDepth() const { return m_holdsDepth; }
    // Ends drawing into the shadow map.
    void endRenderPass(VkCommandBuffer cmd);
    // Inside the render pass: draw into tile `tile` from here on.
    void beginTile(VkCommandBuffer cmd, uint32_t tile);

    // The Vulkan render pass.
    VkRenderPass renderPass() const { return m_renderPass; }
    // The depth format (casters' pipelines made for renderPass() draw into any image of it: PF7's occluders).
    VkFormat format() const { return m_format; }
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
    VkRenderPass m_keepPass = VK_NULL_HANDLE; // loads the image instead of clearing it
    bool m_holdsDepth = false;
    VkFramebuffer m_framebuffer = VK_NULL_HANDLE;
    VkSampler m_sampler = VK_NULL_HANDLE;
};

} // namespace khy
