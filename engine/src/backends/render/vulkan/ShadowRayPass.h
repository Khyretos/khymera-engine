#pragma once

#include "Buffer.h"
#include "VulkanRenderer.h"
#include "khy/ShadowRays.h"

#include <glm/glm.hpp>
#include <volk.h>

#include <chrono>
#include <memory>

namespace khy {

struct ReflectionRays;
class VulkanDevice;

// Ray-traced sun shadows (ENG-F07, khy/ShadowRays.h): after the frame, one
// compute dispatch (engine/shaders/shadow_rays.comp) casts a ray towards the sun
// from each pixel the setting traces, through the frame's khy::RayScene,
// and writes how lit it is and its view depth. The next frame's lit shaders
// read it (khy::LightingBuffer binding 8), reprojected; where they can't,
// the shadow map answers. With ray query (engine/shaders/shadow_rays.comp), or,
// with `software`, through a software khy::RayScene's buffers
// (engine/shaders/shadow_rays_sw.comp, ENG-F86). KHY_SHADOW_RAY_TIMING=1 logs the
// pass's GPU time every 120 frames.
class ShadowRayPass {
public:
    ShadowRayPass(VulkanDevice& device, bool software);
    bool software() const { return m_software; }
    float lastMs() const { return m_lastMs; } // KHY_SHADOW_RAY_TIMING=1: the last 120 frames' average GPU time
    ~ShadowRayPass();
    // Says the GPU is done with this pass (frames that could use it have finished): the destructor then skips its stop of the GPU.
    void gpuIsDone() { m_gpuDone = true; }
    ShadowRayPass(const ShadowRayPass&) = delete;
    ShadowRayPass& operator=(const ShadowRayPass&) = delete;

    // Sizes the image for a scene of `sceneExtent` pixels: call at the start
    // of the frame, before anything reads it (a resize waits for the GPU).
    void prepare(VkExtent2D sceneExtent);
    // Records the rays into cmd after Renderer::endScenePass(). `rays` holds
    // this frame's built scene, its materials and the sun; rays->classic
    // traces every pixel. `point`: the ray-shadowed point light (khy::Light::rayShadows): xyz where it
    // is, w its range, 0 for none; rays towards it stop `pointNear` short (its lamp's body). Hardware
    // rays only: with software ones the point light keeps its shadow map.
    void record(VkCommandBuffer cmd, uint32_t frame, const VulkanRenderer::SceneImages& scene, const glm::mat4& view, const glm::mat4& proj,
                const ReflectionRays& rays, const ShadowRaySettings& settings, const glm::vec4& point = glm::vec4(0.0f), float pointNear = 0.3f);
    void invalidate() { m_ready = false; }
    bool ready() const { return m_ready; }
    VkImageView image() const { return m_image.view; } // GENERAL layout
    VkSampler sampler() const { return m_nearest; }
    const glm::mat4& viewProj() const { return m_viewProj; }
    glm::vec2 size() const { return glm::vec2(static_cast<float>(m_extent.width), static_cast<float>(m_extent.height)); }

private:
    bool m_gpuDone = false; // gpuIsDone()
    struct Image {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
    };
    struct Slot {
        std::unique_ptr<Buffer> materials, params;
        size_t materialCapacity = 0; // RayMaterials
    };
    void destroyImage();
    VkPipeline pipeline(bool multisampled);

    void readTiming(uint32_t slot);

    VulkanDevice& m_device;
    bool m_software = false;
    VkSampler m_nearest = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkPipeline m_pipelines[2] = { VK_NULL_HANDLE, VK_NULL_HANDLE }; // single-sampled depth, multisampled
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_sets[Renderer::kMaxFramesInFlight] = {};
    Slot m_slots[Renderer::kMaxFramesInFlight];
    Image m_image;
    VkExtent2D m_extent{};
    bool m_fresh = true;
    bool m_ready = false;
    glm::mat4 m_viewProj{1.0f};
    // KHY_SHADOW_RAY_TIMING=1: two timestamps per slot round the dispatch.
    VkQueryPool m_timing = VK_NULL_HANDLE;
    float m_timestampPeriod = 1.0f; // ns per tick
    bool m_timed[Renderer::kMaxFramesInFlight] = {};
    double m_timingSum = 0.0;
    uint32_t m_timingCount = 0;
    std::chrono::steady_clock::time_point m_timingStart{};
    float m_lastMs = 0.0f;
};

} // namespace khy
