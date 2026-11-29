#pragma once

#include "VulkanRenderer.h"
#include "khy/ShadingRate.h"

#include <glm/glm.hpp>
#include <vk_mem_alloc.h>
#include <volk.h>

#include <array>
#include <memory>
#include <vector>

namespace khy {

class Buffer;
class VulkanDevice;

// Variable-rate shading's GPU side (ENG-F06, khy/ShadingRate.h). Owns one
// shading-rate image per frame in flight (R8_UINT, a texel per
// VulkanDevice::shadingRateTexel() pixels), attached to the 3D pass, and
// fills it before the pass: one compute dispatch (engine/shaders/shading_rate.comp)
// with the rules of khy::shadingrate, or a clear to full rate when off. Also
// a flat (full-rate) image for offscreen passes laid out like the scene's
// (thumbnails). Owned by khy::Renderer; exists only when the device has a
// shading-rate image.
class ShadingRatePass {
public:
    explicit ShadingRatePass(VulkanDevice& device);
    ~ShadingRatePass();
    ShadingRatePass(const ShadingRatePass&) = delete;
    ShadingRatePass& operator=(const ShadingRatePass&) = delete;

    // The rate image for frame slot `frame`, sized for a `render`-sized 3D
    // image; made again when the size changed (the slot's fence was waited
    // for). For the slot's framebuffer.
    VkImageView view(uint32_t frame, VkExtent2D render);
    // A full-rate image (FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL) big
    // enough for any framebuffer up to 8192 x 8192: for offscreen passes
    // made with Renderer::createSceneCompatiblePass.
    VkImageView flatView();

    struct Frame {
        ShadingRateParams params;            // the effective ones (effectiveShadingRate)
        VkImageView lastFrame = VK_NULL_HANDLE; // last frame's scene light, SHADER_READ_ONLY, single sample; null = none
        VkExtent2D lastFrameExtent{};        // used only when it equals `render`
        VkExtent2D render{};
        std::array<VkRect2D, 4> views{};     // last frame's views (split screen, headset eyes); count 0 = the whole image
        uint32_t viewCount = 0;
        float exposure = 1.0f;
        bool stats = false;                  // keep the rates for stats() (a small copy the CPU reads two frames later)
    };
    // Outside any render pass, before the 3D pass of slot `frame` opens:
    // leaves its rate image in FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL.
    void record(VkCommandBuffer cmd, uint32_t frame, const Frame& f);

    struct Stats {
        bool valid = false;
        float shaded = 1.0f;                 // share of fragment-shader work left (1 = all full rate)
        float full = 1.0f, half = 0.0f, quarter = 0.0f; // share of tiles at 1x1, coarser up to 2x2, coarser still
        VkExtent2D tiles{};
        std::vector<uint8_t> rates;          // the image, row major, for an overlay
    };
    // The rates slot `frame` last wrote with stats on (call after its fence
    // wait, before record() for it).
    const Stats& stats(uint32_t frame);

private:
    struct Slot {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        VkExtent2D render{};
        VkExtent2D tiles{};
        bool zeroed = false;   // full rate, in the attachment layout (nothing to do while off)
        bool laidOut = false;  // in the attachment layout at all
        std::unique_ptr<Buffer> readback;
        size_t readbackCapacity = 0;
        bool statsWritten = false;
    };
    void destroySlot(Slot& s);
    void makeImage(VkExtent2D tiles, VkImageUsageFlags usage, VkImage& image, VmaAllocation& alloc, VkImageView& view);

    VulkanDevice& m_device;
    VkExtent2D m_texel{ 8, 8 };
    VkSampler m_nearest = VK_NULL_HANDLE;
    VkDescriptorSetLayout m_setLayout = VK_NULL_HANDLE;
    VkPipelineLayout m_layout = VK_NULL_HANDLE;
    VkPipeline m_pipeline = VK_NULL_HANDLE;
    bool m_serial = false; // KHY_VRS_ANALYSIS=serial
    VkDescriptorPool m_pool = VK_NULL_HANDLE;
    VkDescriptorSet m_sets[Renderer::kMaxFramesInFlight] = {};
    Slot m_slots[Renderer::kMaxFramesInFlight];
    // A 1x1 black image bound when there is no last frame to read; the 4-byte stats buffer bound when stats are off.
    VkImage m_dummy = VK_NULL_HANDLE;
    VmaAllocation m_dummyAlloc = VK_NULL_HANDLE;
    VkImageView m_dummyView = VK_NULL_HANDLE;
    std::unique_ptr<Buffer> m_dummyBuffer;
    VkImage m_flat = VK_NULL_HANDLE;
    VmaAllocation m_flatAlloc = VK_NULL_HANDLE;
    VkImageView m_flatView = VK_NULL_HANDLE;
    Stats m_stats;
};

} // namespace khy
