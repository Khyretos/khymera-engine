#pragma once

#include <volk.h>

#include <cstdint>
#include <memory>

namespace khy {

class VulkanDevice;

// FSR 3 frame generation (ENG-F14; AMD FidelityFX SDK 1.1 frame
// interpolation and optical flow, MIT, third_party/fidelityfx-fsr3): from this
// frame's finished picture (tone mapped, without the HUD) and FSR 3.1's
// dilated depth, dilated motion and reconstructed previous depth, a picture
// halfway between the last frame and this one. The renderer presents it
// before this frame (khy::Renderer::setFrameGeneration). Only built with
// KHY_HAS_FSR3 (exists() says); in a file of its own for the same reason as
// Fsr3Upscaler (the SDK's backend shares names with FSR 2's).
class Fsr3FrameGen {
public:
    static bool exists();
    explicit Fsr3FrameGen(VulkanDevice& device);
    ~Fsr3FrameGen();
    Fsr3FrameGen(const Fsr3FrameGen&) = delete;
    Fsr3FrameGen& operator=(const Fsr3FrameGen&) = delete;

    // Contexts for these sizes and the picture's format (made again when one
    // changes); false when they can't be made (then frames aren't generated).
    bool ensure(VkExtent2D render, VkExtent2D display, VkFormat pictureFormat);
    void release();

    struct Image {
        VkImage image = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkExtent2D extent{};
        VkImageUsageFlags usage = 0;
    };
    struct Dispatch {
        Image picture;                               // display size, SHADER_READ_ONLY: this frame without the HUD
        Image output;                                // display size, GENERAL, storage: the generated picture
        Image dilatedDepth, dilatedMotion, prevDepth; // render size, GENERAL: Fsr3Upscaler::sharedImages()
        float frameMs = 16.7f;
        float nearPlane = 0.1f, farPlane = 100.0f, fovYRadians = 0.8f;
        bool reset = false; // a cut: nothing to interpolate from
        uint64_t frameId = 0; // +1 every frame; any other step resets
    };
    // Records optical flow and frame interpolation into cmd; false when it failed.
    bool dispatch(VkCommandBuffer cmd, const Dispatch& d);

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace khy
