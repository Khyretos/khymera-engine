#pragma once

// RmlUi's renderer for the GPU in use, as UiModule sees it: an Rml::RenderInterface plus the frame's start and end.
// The Vulkan one is in vulkan/ (RmlVulkanRenderInterface); the GL tier uses RmlUi's own GL3 renderer.

#include "kke/rhi/CommandList.h"

#include <RmlUi/Core/RenderInterface.h>
#include <glm/glm.hpp>

#include <memory>

namespace kke {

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
};

// The Vulkan tier's (vulkan/RmlVulkanRenderInterface.cpp): draws in the app's overlay pass.
std::unique_ptr<RmlFrameRenderer> makeRmlVulkanRenderer(Application& app);

} // namespace kke
