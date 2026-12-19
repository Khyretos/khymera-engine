#pragma once

#include <volk.h>

#include <vector>

namespace khy {
class Window;
}

// What Vulkan needs from the window (through SDL's Vulkan support): the instance
// extensions, the loader's entry point and the surface.
namespace khy::vk {

// Instance extensions needed to make a surface on this platform.
std::vector<const char*> instanceExtensions();
// vkGetInstanceProcAddr of the Vulkan library the window loaded (Window::vulkanLibrary), or null.
PFN_vkGetInstanceProcAddr getInstanceProcAddr();
// The window's Vulkan surface; throws when there is none.
VkSurfaceKHR createSurface(const Window& window, VkInstance instance);
// The surface of one of the window's extra windows (Window::openExtra, G640); null when it has none.
VkSurfaceKHR createSurface(const Window& window, int extraId, VkInstance instance);

} // namespace khy::vk
