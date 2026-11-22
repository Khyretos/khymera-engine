#pragma once

// How DebugUi's panels reach the GPU: one per graphics API (the GL one in DebugUi.cpp, the Vulkan one in
// vulkan/DebugUiVulkan.cpp). Made after ImGui's context exists, destroyed before it goes.

#include "DebugUi.h"

#include <cstdint>

struct ImDrawData;

namespace kke {

struct DebugUi::Renderer {
    virtual ~Renderer() = default;
    // Before ImGui::NewFrame.
    virtual void newFrame() = 0;
    // Draws `data`: into `list` (Vulkan, inside the overlay pass), or the bound framebuffer (GL, list null).
    virtual void draw(ImDrawData* data, rhi::CommandList* list) = 0;
    // A sampled picture as an ImGui texture id (0: not supported here).
    virtual uint64_t addTexture(const rhi::TextureRef&) { return 0; }
    virtual void removeTexture(uint64_t) {}
};

} // namespace kke
