#pragma once

#include <glm/glm.hpp>
#include <volk.h>
#include <vk_mem_alloc.h>

#include <array>

namespace kke {

class VulkanDevice;

// Volumetric clouds at half resolution (the living sky; engine/shaders/clouds.comp): a compute
// dispatch before the scene marches the clouds for every other pixel each way and blends
// them with the last frames (two images, written in turn), and the sky (sky.frag, through
// kke::LightingBuffer binding 24) reads the result with linear filtering. A quarter of the
// rays the sky would march itself; the full-resolution march in sky.frag stays for split
// screen and for KKE_CLOUDS_FULL_RES=1.
class CloudPass {
public:
    CloudPass(VulkanDevice& device, VkDescriptorSetLayout lightingLayout);
    ~CloudPass();
    CloudPass(const CloudPass&) = delete;
    CloudPass& operator=(const CloudPass&) = delete;

    // Each frame, before the lighting buffer is written: the scene's size (a new one makes new
    // images, waiting for the GPU), and the turn to the other image.
    void beginFrame(const glm::uvec2& sceneSize);
    // Records the dispatch, outside a render pass: `lighting` is this frame's lighting set.
    void record(VkCommandBuffer cmd, VkDescriptorSet lighting, const glm::mat4& invViewProj, const glm::mat4& prevViewProj);
    VkImageView image() const { return m_images[m_turn].view; } // what this frame writes and the sky reads
    VkSampler sampler() const { return m_linear; }
    // How much of the last frames this frame keeps: 0 on the first frame after new images.
    float history() const { return m_fresh ? 0.0f : 0.85f; }
    glm::uvec2 size() const { return m_size; }

private:
    struct Image {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
    };
    void destroyImages();

    VulkanDevice& m_device;
    VkSampler m_linear = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, 2> m_sets{}; // [t]: writes image t, reads the other
    std::array<Image, 2> m_images;
    glm::uvec2 m_sceneSize{ 0 }, m_size{ 0 };
    uint32_t m_turn = 0;
    bool m_fresh = true;     // the images hold nothing yet (first frame: no history)
    bool m_undefined = true; // and are still in the UNDEFINED layout
};

} // namespace kke
