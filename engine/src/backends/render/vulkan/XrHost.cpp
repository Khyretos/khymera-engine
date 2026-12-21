#include "../../../XrHost.h"

#include "khy/Application.h"
#include "khy/Viewports.h"
#include "VulkanDevice.h"
#include "VulkanRenderer.h"
#include "VulkanViews.h"
#include "Xr.h"

#include <utility>

namespace khy::xrhost {

namespace {
// Left eye on the left half of the image, right eye on the right (XrModule's eye views use the same halves).
constexpr ViewRect kEyeRects[2] = { { 0.0f, 0.0f, 0.5f, 1.0f }, { 0.5f, 0.0f, 0.5f, 1.0f } };
} // namespace

bool attach(Application& app, XrSession& session, std::function<bool()> drawing, std::string* error) {
    // The headset binds to the Vulkan device itself (OpenXR's Vulkan binding).
    VulkanRenderer& renderer = app.vulkanRenderer();
    VulkanDevice& device = renderer.device();
    XrSession::GpuBinding gpu;
    gpu.instance = device.instance();
    gpu.physicalDevice = device.physicalDevice();
    gpu.device = device.device();
    gpu.queueFamily = device.queueFamilies().graphicsFamily();
    gpu.queueIndex = 0;
    gpu.windowFormat = renderer.overlayTarget().colorFormat;
    if (!session.bind(gpu, error)) return false;
    // The headset paces the frames (xrWaitFrame); the window waiting for its own refresh as well would halve the rate.
    renderer.setVSync(false);
    // Both eyes side by side, each at the headset's own size: the scene is drawn at that size, not the window's.
    const xr::Size eye = session.eyeExtent();
    renderer.setHeadsetOutput({ 2 * eye.width, eye.height });
    renderer.setFrameTap([&session, movedDrawing = std::move(drawing)](VkCommandBuffer cmd, const VulkanRenderer::TapImages& images) {
        if (!movedDrawing()) return;
        XrSession::ImageCopy eyes;
        eyes.cmd = cmd;
        eyes.image = images.image;
        eyes.extent = images.extent;
        eyes.rects[0] = viewPixels(kEyeRects[0], images.extent);
        eyes.rects[1] = viewPixels(kEyeRects[1], images.extent);
        session.copyEyes(eyes);
        // Menus and HUDs: on a panel in front of the player, in both eyes.
        if (images.overlay) {
            XrSession::ImageCopy panel;
            panel.cmd = cmd;
            panel.image = images.overlay;
            panel.extent = images.overlayExtent;
            session.copyPanel(panel);
        }
    });
    return true;
}

void detach(Application& app) {
    app.vulkanRenderer().setFrameTap({});
    app.vulkanRenderer().setHeadsetOutput({}); // back to the window's size
}

} // namespace khy::xrhost
