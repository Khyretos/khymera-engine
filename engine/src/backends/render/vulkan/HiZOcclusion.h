#pragma once
// Credit: see kke/HiZ.h.

// PF7, GPU occlusion for GpuCuller (docs/OPTIMIZATION.md #58): the camera's depth of the copies that were seen
// last frame, drawn again at this frame's places before anything else, and its pyramid (hiz_build.comp), each
// level the farthest depth of 2x2 of the one above. gpu_cull.comp then skips every copy of the camera's pass
// whose box is behind it. The occluders are this frame's own geometry, so nothing that shows is ever skipped;
// what was hidden last frame and shows now is still tested, and drawn.

#include <vk_mem_alloc.h>
#include <volk.h>

#include <cstdint>
#include <vector>

namespace kke {

class VulkanDevice;

class HiZOcclusion {
public:
    // Starts with a 1x1 stand-in pyramid, so a culler's descriptor is always valid.
    explicit HiZOcclusion(VulkanDevice& device);
    ~HiZOcclusion();
    HiZOcclusion(const HiZOcclusion&) = delete;
    HiZOcclusion& operator=(const HiZOcclusion&) = delete;

    // The depth image (depthFormat, drawn with a pipeline made for depthPass: one depth attachment, its final
    // layout SHADER_READ_ONLY, as the shadow map's) and the pyramid for this size; made anew only when it
    // changes (waits for the GPU then).
    void ensure(VkExtent2D extent, VkRenderPass depthPass, VkFormat depthFormat);
    VkExtent2D extent() const { return m_extent; }
    uint32_t levels() const { return m_levels; }

    // Before the first use of a frame, outside any pass: the stand-in (or a new pyramid) into its layout.
    void prepare(VkCommandBuffer cmd);
    // The occluders' depth: begins the pass on the depth image (cleared to far), viewport and scissor its size.
    void beginDepth(VkCommandBuffer cmd);
    // Ends that pass and builds the pyramid, readable by compute shaders afterwards.
    void endDepthAndBuild(VkCommandBuffer cmd);

    VkImageView pyramidView() const { return m_pyramidView; }
    VkSampler sampler() const { return m_sampler; }
    // Changes whenever the pyramid is made anew (a descriptor naming it must be written again).
    uint64_t version() const { return m_version; }

private:
    void destroyTarget();
    void makePyramid(VkExtent2D extent);

    VulkanDevice& m_device;
    VkSampler m_sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_pipelineLayout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    std::vector<VkDescriptorSet> m_sets; // one per level

    VkExtent2D m_extent{ 0, 0 };
    VkRenderPass m_pass = VK_NULL_HANDLE; // not owned
    VkFormat m_depthFormat = VK_FORMAT_UNDEFINED;
    VkImage m_depth = VK_NULL_HANDLE;
    VmaAllocation m_depthAlloc = VK_NULL_HANDLE;
    VkImageView m_depthView = VK_NULL_HANDLE;
    VkFramebuffer m_framebuffer = VK_NULL_HANDLE;

    VkImage m_pyramid = VK_NULL_HANDLE;
    VmaAllocation m_pyramidAlloc = VK_NULL_HANDLE;
    VkImageView m_pyramidView = VK_NULL_HANDLE;    // every level, for gpu_cull.comp
    std::vector<VkImageView> m_levelViews;         // one level each, for the build
    uint32_t m_levels = 0;
    bool m_needsLayout = true; // a new pyramid starts UNDEFINED
    uint64_t m_version = 0;
};

} // namespace kke
