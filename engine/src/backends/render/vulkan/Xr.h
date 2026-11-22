#pragma once

// The headset's Vulkan side (engine/src/backends/render/vulkan/Xr.cpp): what kke::XrSession needs from the render backend
// to bind to its device and to copy the frame into the headset. Engine code includes kke/XrSession.h.

#include "kke/XrSession.h"

#include <volk.h>

namespace kke {

// The device and queue the headset draws with, and the window's swapchain format: the eyes get one that copies to it
// unchanged (sRGB stays sRGB).
struct XrSession::GpuBinding {
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    uint32_t queueFamily = 0, queueIndex = 0;
    VkFormat windowFormat = VK_FORMAT_UNDEFINED;
};

// A picture to copy into the headset: recorded into `cmd`; `image` is in PRESENT_SRC_KHR and is left there. `rects`: one per
// eye (copyEyes only).
struct XrSession::ImageCopy {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    VkImage image = VK_NULL_HANDLE;
    VkExtent2D extent{ 0, 0 };
    VkRect2D rects[2]{};
};

} // namespace kke
