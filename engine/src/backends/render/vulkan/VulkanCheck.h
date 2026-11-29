#pragma once

#include <volk.h>
#include <stdexcept>
#include <string>

namespace khy {

// Throws with a message when a Vulkan call did not succeed.
inline void vk_check(VkResult result, const char* what) {
    if (result != VK_SUCCESS) {
        throw std::runtime_error(std::string("Vulkan error (") +
                                  std::to_string(static_cast<int>(result)) +
                                  ") in: " + what);
    }
}

} // namespace khy

#define VK_CHECK(expr) ::khy::vk_check((expr), #expr)
