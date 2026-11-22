#pragma once

#include "VulkanRenderer.h"

#include <glm/glm.hpp>
#include <volk.h>

#include <functional>
#include <memory>
#include <vector>

namespace kke {

class VulkanDevice;

// FSR 2.2 or FSR 3.1 temporal upscaling (ENG-F14, kke/Upscale.h; AMD
// FidelityFX, MIT, third_party/fidelityfx-fsr2 and -fsr3; 3.1 through
// Fsr3Upscaler): this frame's HDR scene at render size, its depth and
// motion vectors (made here from the depth and the two cameras:
// engine/shaders/motion_vectors.comp, then objects' own) in, the scene at display
// size out, sharpened. Both versions take the same inputs and jitter. The renderer jitters the camera with jitter(); the tone
// map then reads output() as it is. Owned by kke::Renderer; only built
// with KKE_HAS_FSR2 (exists() says).
class Fsr2Pass {
public:
    static bool exists();
    explicit Fsr2Pass(VulkanDevice& device);
    ~Fsr2Pass();
    Fsr2Pass(const Fsr2Pass&) = delete;
    Fsr2Pass& operator=(const Fsr2Pass&) = delete;

    // The sub-pixel jitter (pixels) for frame `index` at these sizes.
    static glm::vec2 jitter(uint32_t index, VkExtent2D render, VkExtent2D display);

    struct Frame {
        VkImage color = VK_NULL_HANDLE;   // render size, kSceneColorFormat, SHADER_READ_ONLY_OPTIMAL
        VkImageView colorView = VK_NULL_HANDLE;
        VkImage depth = VK_NULL_HANDLE;   // render size, DEPTH_STENCIL_READ_ONLY_OPTIMAL (left so)
        VkImageView depthView = VK_NULL_HANDLE; // depth aspect only
        VkFormat depthFormat = VK_FORMAT_UNDEFINED;
        bool depthHasStencil = false;
        VkExtent2D render{}, display{};
        glm::mat4 jitteredViewProj{1.0f}, viewProj{1.0f}, previousViewProj{1.0f}; // this frame's with and without jitter, last frame's without
        glm::vec2 jitterPixels{0.0f};
        float nearPlane = 0.1f, farPlane = 100.0f, fovYRadians = 0.8f;
        float frameMs = 16.7f;
        float sharpness = 0.5f; // 0 none .. 1 most
        bool reset = false;     // a cut: forget the history
        bool fsr3 = false;      // FSR 3.1's upscaler instead of FSR 2's
        VkImageView depthFullView = VK_NULL_HANDLE; // every aspect, for the object motion pass's depth test
        std::function<void(const Renderer::ObjectMotionPass&)> objects; // per-object motion over the camera's, or none
    };
    // Records everything into cmd; false when it couldn't (then the caller upscales another way).
    bool record(VkCommandBuffer cmd, uint32_t frameSlot, const Frame& f);
    VkImageView output() const; // display size, GENERAL
    VkImage outputImage() const;
    // FSR 3.1's upscaler when it ran (its images feed frame generation), else null.
    const class Fsr3Upscaler* fsr3() const;

private:
    static void finish(VkCommandBuffer cmd, VkImage depth, VkImageAspectFlags depthAspect, VkImage output);
    struct Impl;
    std::unique_ptr<Impl> m;
};

} // namespace kke
