#pragma once

#include "ColorFormats.h"

#include <volk.h>
#include <vk_mem_alloc.h>
#include <vector>
#include <cstdint>

namespace khy {

class VulkanDevice;
class Window;

// The images that are shown in the window.
class SwapChain {
public:
    // `windowId` 0 and no surface: the window's own, on the device's surface. Else one of its extra windows
    // (Window::openExtra, G640) on that window's surface, which the caller made and destroys after this.
    SwapChain(VulkanDevice& device, Window& window, int windowId = 0, VkSurfaceKHR extraSurface = VK_NULL_HANDLE);
    ~SwapChain();

    SwapChain(const SwapChain&) = delete;
    SwapChain& operator=(const SwapChain&) = delete;

    // Makes it again, for a new window size. Not while surfaceSize() is 0 x 0 (khy::surfaceDrawable).
    void recreate();
    // The surface's size now, in pixels: 0 x 0 for a minimised window on Windows.
    VkExtent2D surfaceSize() const;

    // true: FIFO (waits for the display's refresh — no tearing, capped
    // frame rate, least power). false: MAILBOX (no tearing, uncapped),
    // falling back to IMMEDIATE, then FIFO if neither is supported.
    // Takes effect on the next recreate().
    void setVSync(bool vsync) { m_vsync = vsync; }
    bool vsync() const { return m_vsync; }
    // Ask for images that can be copied from (screenshots: the benchmark's
    // Renderer::requestCapture). Off by default: some mobile drivers
    // store readable images less efficiently. Takes effect on recreate().
    void setReadable(bool readable) { m_wantReadable = readable; }
    // The current images can be copied from.
    bool readable() const { return m_readable; }

    // The Vulkan swap chain.
    VkSwapchainKHR handle() const { return m_swapChain; }
    // The format of the images.
    VkFormat imageFormat() const { return m_imageFormat; }
    // True for an *_SRGB format (the GPU encodes); false for a UNORM one
    // (10-bit, or a display that offers nothing else), where shaders write
    // sRGB-encoded values themselves.
    bool encodesSrgb() const { return formatEncodesSrgb(m_imageFormat); }
    VkFormat depthFormat() const { return m_depthFormat; }
    VkExtent2D extent() const { return m_extent; }
    VkRenderPass renderPass() const { return m_renderPass; }
    // Compatible with renderPass(), but loads the colour instead of
    // clearing it (starts in COLOR_ATTACHMENT_OPTIMAL): resuming the frame.
    VkRenderPass overlayPass() const { return m_overlayPass; }
    VkImage image(uint32_t index) const { return m_images[index]; }
    // True when the screen is turned (a phone in landscape) and the system
    // compositor rotates each frame for us. Presenting then reports
    // VK_SUBOPTIMAL_KHR every frame, which is expected, not a reason to
    // recreate the swapchain.
    bool compositorRotates() const { return m_compositorRotates; }
    // True when the screen has turned since the swapchain was made (a
    // phone rotated from landscape to portrait or back): time to recreate.
    bool screenTurned() const;
    VkFramebuffer framebuffer(uint32_t index) const { return m_framebuffers[index]; }
    size_t imageCount() const { return m_images.size(); }
    bool hasStencil() const { return m_hasStencil; }

private:
    void create();
    void createDepthResources();
    void createRenderPass();
    void createFramebuffers();
    void cleanup();

    VulkanDevice& m_device;
    Window& m_window;
    int m_windowId = 0;                      // Window::framebufferSizeOf's id: 0 the main window
    VkSurfaceKHR m_surface = VK_NULL_HANDLE; // an extra window's; null: the device's own
    VkSurfaceKHR presentSurface() const;

    VkSwapchainKHR m_swapChain = VK_NULL_HANDLE;
    VkSwapchainKHR m_oldSwapChain = VK_NULL_HANDLE; // only while recreate() makes the new one
    std::vector<VkImage> m_images;
    std::vector<VkImageView> m_imageViews;
    std::vector<VkFramebuffer> m_framebuffers;
    VkRenderPass m_renderPass = VK_NULL_HANDLE;
    VkRenderPass m_overlayPass = VK_NULL_HANDLE;
    bool m_wantReadable = false, m_readable = false;
    bool m_compositorRotates = false;
    VkSurfaceTransformFlagBitsKHR m_surfaceTransform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;

    VkImage m_depthImage = VK_NULL_HANDLE;
    VmaAllocation m_depthImageAllocation = VK_NULL_HANDLE;
    VkImageView m_depthImageView = VK_NULL_HANDLE;
    VkFormat m_depthFormat = VK_FORMAT_D32_SFLOAT;
    bool m_hasStencil = false;

    bool m_vsync = false; // matches this engine's behavior before the setting existed
    VkFormat m_imageFormat{};
    int m_loggedPresentMode = -1; // the present mode the log last named (G849), -1: none yet
    VkExtent2D m_extent{};
};

} // namespace khy
