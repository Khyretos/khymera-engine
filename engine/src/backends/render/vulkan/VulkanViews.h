#pragma once

// Viewports.h's pixel layout in Vulkan's types, for the engine's own renderer (a game never needs it).

#include "kke/Viewports.h"

#include <volk.h>

namespace kke {

// viewPixels() as a Vulkan rectangle.
inline VkRect2D viewPixels(const ViewRect& r, VkExtent2D extent) {
    const PixelRect p = viewPixels(r, PixelSize{ extent.width, extent.height });
    return { { p.x, p.y }, { p.width, p.height } };
}
// viewAspect() for a Vulkan extent.
inline float viewAspect(const ViewRect& r, VkExtent2D extent) { return viewAspect(r, PixelSize{ extent.width, extent.height }); }

} // namespace kke
