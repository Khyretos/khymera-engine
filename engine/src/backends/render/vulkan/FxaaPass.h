#pragma once
// Credit: see shaders/fxaa.comp (Lottes, FXAA 2009).

#include "VulkanRenderer.h"

#include <volk.h>

namespace khy {

class VulkanDevice;

// Fast approximate anti-aliasing (PF10): one compute step over the finished scene image, before the tone map reads
// it (shaders/fxaa.comp). The cheap option beside SMAA. Owned by khy::Renderer.
class FxaaPass {
public:
    // `cmaa` picks shaders/cmaa.comp (edge-run smoothing) instead of shaders/fxaa.comp.
    explicit FxaaPass(VulkanDevice& device, bool cmaa = false);
    ~FxaaPass();
    FxaaPass(const FxaaPass&) = delete;
    FxaaPass& operator=(const FxaaPass&) = delete;

    // Records the step for the scene image `scene` (SHADER_READ_ONLY) of `extent` pixels; `frame` is the
    // frame-in-flight slot. Afterwards output() holds the smoothed image, readable by fragment shaders.
    void record(VkCommandBuffer cmd, uint32_t frame, VkImageView scene, VkExtent2D extent);
    bool cmaa() const { return m_cmaa; }
    VkImageView output() const { return m_output.view; } // GENERAL layout

private:
    struct Image {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
    };
    void ensureImage(VkExtent2D extent);
    void destroyImage();

    VulkanDevice& m_device;
    bool m_cmaa = false;
    VkSampler m_nearest = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_sets[Renderer::kMaxFramesInFlight] = {};
    Image m_output;
    VkExtent2D m_extent{};
    bool m_fresh = true;
};

} // namespace khy
