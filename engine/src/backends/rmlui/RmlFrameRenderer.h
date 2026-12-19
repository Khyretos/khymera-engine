#pragma once

// RmlUi's renderer for the GPU in use, as UiModule sees it: an Rml::RenderInterface plus the frame's start and end.
// The Vulkan one is in vulkan/ (RmlVulkanRenderInterface); the GL tier uses RmlUi's own GL3 renderer.

#include "khy/rhi/CommandList.h"

#include <RmlUi/Core/RenderInterface.h>
#include <glm/glm.hpp>

#include <functional>
#include <memory>

namespace khy {

class Application;

class RmlFrameRenderer : public Rml::RenderInterface {
public:
    // Right before Rml::Context::Render(): draw into `list` (inside the overlay pass). `screenSizePixels` is the whole
    // frame; `origin` is where the context's (0,0) sits in it, so a context sized to the safe area draws inside it.
    virtual void beginFrame(rhi::CommandList& list, glm::vec2 screenSizePixels, glm::vec2 origin) = 0;
    // Right after Rml::Context::Render(): leaves the frame's pass open for whatever draws after the UI.
    virtual void endFrame() = 0;
    // True once, the first time a backdrop-filter needed to read the frame's own image and couldn't: UiModule then asks
    // the renderer for a readable frame (Renderer::enableCapture()).
    virtual bool takeReadableRequest() = 0;
    // G640: the UI over the game's extra windows too (Application::openWindow). `draw(windowId)` is called in each
    // extra window's own pass, between this renderer's begin and end for that window, with the main window's (0, 0)
    // put where the main window sits beside it (Application::windowInMain); it draws the context again. An empty
    // function stops it. The GL tier has no extra windows (nothing happens).
    virtual void drawOverWindows(std::function<void(int windowId)> draw) { (void)draw; }
};

// The Vulkan tier's (vulkan/RmlVulkanRenderInterface.cpp): draws in the app's overlay pass.
std::unique_ptr<RmlFrameRenderer> makeRmlVulkanRenderer(Application& app);

} // namespace khy
