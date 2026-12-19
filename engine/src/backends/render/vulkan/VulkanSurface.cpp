#include "VulkanSurface.h"
#include "khy/Window.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <stdexcept>
#include <string>

namespace khy::vk {

PFN_vkGetInstanceProcAddr getInstanceProcAddr() {
    return reinterpret_cast<PFN_vkGetInstanceProcAddr>(SDL_Vulkan_GetVkGetInstanceProcAddr());
}

std::vector<const char*> instanceExtensions() {
    Uint32 count = 0;
    char const* const* extensions = SDL_Vulkan_GetInstanceExtensions(&count);
    if (!extensions) {
        throw std::runtime_error(std::string("SDL_Vulkan_GetInstanceExtensions failed: ") + SDL_GetError());
    }
    return std::vector<const char*>(extensions, extensions + count);
}

VkSurfaceKHR createSurface(const Window& window, VkInstance instance) {
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (!SDL_Vulkan_CreateSurface(window.handle(), instance, nullptr, &surface)) {
        throw std::runtime_error(std::string("SDL_Vulkan_CreateSurface failed: ") + SDL_GetError());
    }
    return surface;
}

VkSurfaceKHR createSurface(const Window& window, int extraId, VkInstance instance) {
    SDL_Window* w = window.handleOf(extraId);
    VkSurfaceKHR surface = VK_NULL_HANDLE;
    if (!w || !SDL_Vulkan_CreateSurface(w, instance, nullptr, &surface)) return VK_NULL_HANDLE;
    return surface;
}

} // namespace khy::vk
