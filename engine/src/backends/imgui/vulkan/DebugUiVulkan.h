#pragma once

// The tool UI (DebugUi) drawn with ImGui's Vulkan renderer: what Application makes on the Vulkan tier.

#include "DebugUi.h"
#include "NativeHandles.h"

#include <cstdint>
#include <memory>

namespace khy {

class VulkanDevice;
class Window;

// Draws in `renderPass` (the overlay pass) with `imageCount` swapchain images. targetEncoded: the swapchain is UNORM
// (10-bit), so ImGui's sRGB colours are written as they are instead of converted to linear first.
std::unique_ptr<DebugUi> makeDebugUi(Window& window, VulkanDevice& device, VkRenderPass renderPass, uint32_t imageCount, bool targetEncoded);

} // namespace khy
