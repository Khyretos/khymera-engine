#pragma once
// Credit: see khy/PathTrace.h.

#include "Buffer.h"
#include "ReflectionPass.h"
#include "VulkanRenderer.h"

#include <glm/glm.hpp>
#include <volk.h>

#include <memory>

namespace khy {

class VulkanDevice;

// The path-traced reference view (task 68b, khy/PathTrace.h): after the scene pass, one compute dispatch
// (engine/shaders/path_trace.comp) traces a path per pixel through the frame's ray scene (classic: full meshes) and
// adds it to a running sum in a 32-bit float image of its own; the average goes over the scene's light, so the tone
// map, bloom and the rest of the post treat it like the real-time picture. The sum starts again when the camera moves,
// the window changes size, or pathtrace::restart()/setSettings() is called; it stops growing at Settings::maxSamples.
// Ray query only: the software ray scene has no materials.
class PathTracePass {
public:
    explicit PathTracePass(VulkanDevice& device);
    ~PathTracePass();
    PathTracePass(const PathTracePass&) = delete;
    PathTracePass& operator=(const PathTracePass&) = delete;

    // Records the trace into cmd, after Renderer::endScenePass() (the scene's colour is SHADER_READ_ONLY then, and is
    // again when this returns). `rays` is the frame's built ray scene (Application::buildRayScene, classic). Reports
    // through pathtrace::report.
    void record(VkCommandBuffer cmd, uint32_t frame, const VulkanRenderer::SceneImages& scene, const glm::mat4& view,
                const glm::mat4& proj, const ReflectionRays& rays);
    // Samples per pixel in the picture now.
    int samples() const { return m_samples; }

private:
    void ensureImage(VkExtent2D extent);
    void destroyImage();

    VulkanDevice& m_device;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_sets[Renderer::kMaxFramesInFlight] = {};
    struct Slot {
        std::unique_ptr<Buffer> materials, params;
        size_t materialCapacity = 0;
    };
    Slot m_slots[Renderer::kMaxFramesInFlight];
    VkImage m_accum = VK_NULL_HANDLE;
    VmaAllocation m_accumAlloc = VK_NULL_HANDLE;
    VkImageView m_accumView = VK_NULL_HANDLE;
    VkExtent2D m_extent{};
    bool m_fresh = true;     // the sum image is UNDEFINED
    int m_samples = 0;       // in the sum now
    uint64_t m_generation = 0;
    glm::mat4 m_viewProj{ 0.0f };
};

} // namespace khy
