#pragma once

#include <volk.h>

#include <memory>

namespace khy {

class VulkanDevice;

// FSR 3.1's upscaler (ENG-F14, khy/Upscale.h; AMD FidelityFX SDK 1.1, MIT,
// third_party/fidelityfx-fsr3): the same inputs as FSR 2 (Fsr2Pass makes the
// motion vectors and lays the images out, then hands them here), a newer
// algorithm (less ghosting on thin and moving things). In its own file
// because the SDK's Vulkan backend and FSR 2's share names (see
// third_party/fidelityfx-fsr3/khy_names.h). Only built with KHY_HAS_FSR3
// (exists() says).
class Fsr3Upscaler {
public:
    static bool exists();
    explicit Fsr3Upscaler(VulkanDevice& device);
    ~Fsr3Upscaler();
    Fsr3Upscaler(const Fsr3Upscaler&) = delete;
    Fsr3Upscaler& operator=(const Fsr3Upscaler&) = delete;

    // A context for these sizes (made again when they change); false when it can't.
    bool ensure(VkExtent2D render, VkExtent2D display);
    void release(); // the context, until the next ensure()

    struct Image {
        VkImage image = VK_NULL_HANDLE;
        VkFormat format = VK_FORMAT_UNDEFINED;
        VkExtent2D extent{};
        VkImageUsageFlags usage = 0;
    };
    struct Dispatch {
        Image color, depth, motion, output; // color, depth, motion SHADER_READ_ONLY; output GENERAL
        float jitterX = 0.0f, jitterY = 0.0f;
        float sharpness = 0.5f, frameMs = 16.7f;
        float nearPlane = 0.1f, farPlane = 100.0f, fovYRadians = 0.8f;
        bool reset = false;
    };
    // Records FSR 3.1 into cmd; false when it failed.
    bool dispatch(VkCommandBuffer cmd, const Dispatch& d);
    // The three images it shares with frame generation (Fsr3FrameGen), as the
    // last dispatch left them in GENERAL: dilated depth, dilated motion,
    // reconstructed previous depth, at render size. False before a context.
    bool sharedImages(Image out[3]) const;

private:
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace khy
