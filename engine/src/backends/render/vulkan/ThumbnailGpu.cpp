#include "../../../ThumbnailGpu.h"

#include "khy/Application.h"
#include "khy/Thumbnails.h"
#include "Buffer.h"
#include "DebugUi.h"
#include "LightingBuffer.h"
#include "QueueWait.h"
#include "VulkanCheck.h"
#include "VulkanCommandList.h"
#include "VulkanDevice.h"
#include "VulkanRenderer.h"

#include <array>
#include <exception>
#include <string>
#include <utility>
#include <vector>

namespace khy {

namespace {

// ThumbnailModule's GPU side on Vulkan: a scratch target laid out like the scene pass (formats, MSAA, resolve), so
// ModelModule's lit pipeline draws in it unchanged; the HDR colour copied to a read back buffer; the finished pictures
// copied into an atlas the tool UI samples.
class VulkanThumbnailGpu final : public ThumbnailGpu {
public:
    VulkanThumbnailGpu(Application& app, uint32_t tile, uint32_t atlas, uint32_t renders, uint32_t uploads, uint32_t frames, const Lighting& light);
    ~VulkanThumbnailGpu() override;

    uint64_t atlasTexture() const override { return m_uiTexture; }
    rhi::BindGroup lightingGroup() const override { return m_lighting->group(); }
    void readBack(uint32_t frame, uint16_t* out, size_t tiles) override;
    void uploadTiles(rhi::CommandList& list, uint32_t frame, const uint8_t* rgba, const TileCopy* places, size_t count) override;
    void renderTile(rhi::CommandList& list, uint32_t frame, uint32_t index, const std::function<void(rhi::CommandList&)>& draw) override;
    void endFrame(rhi::CommandList& list, bool rendered) override;
    void waitIdle() override { waitDeviceIdle(m_device.device()); }

private:
    struct Image {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
    };
    void makeImage(Image& img, uint32_t size, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect, uint32_t samples = 1);
    void atlasToTransfer(VkCommandBuffer cmd);
    VkDeviceSize tileBytes() const { return VkDeviceSize(m_tile) * m_tile * 4; }
    VkDeviceSize hdrTileBytes() const { return tileBytes() * 2; } // the scene's HDR format: four half floats a pixel

    VulkanDevice& m_device;
    uint32_t m_tile;
    VkRenderPass m_pass = VK_NULL_HANDLE;
    Image m_atlas, m_scratchColor, m_scratchDepth;
    Image m_scratchMsaa; // with MSAA: the multisampled colour, resolved into m_scratchColor
    uint32_t m_samples = 1;
    VkFramebuffer m_framebuffer = VK_NULL_HANDLE;
    uint64_t m_uiTexture = 0;
    std::unique_ptr<LightingBuffer> m_lighting;
    std::vector<std::unique_ptr<Buffer>> m_readback, m_upload;
    bool m_atlasReady = false;      // cleared and in the shader-read layout
    bool m_atlasInTransfer = false; // this frame moved it to the copy layout
};

VulkanThumbnailGpu::VulkanThumbnailGpu(Application& app, uint32_t tile, uint32_t atlas, uint32_t renders, uint32_t uploads, uint32_t frames,
                                       const Lighting& light)
    : m_device(app.device()), m_tile(tile) {
    VulkanRenderer& r = app.vulkanRenderer();
    const VkFormat colorFormat = r.colorFormat(); // HDR scene light; tone mapped on the CPU after the read back
    const VkFormat depthFormat = r.depthFormat();
    // Left as an attachment; the barrier after the pass moves it to TRANSFER_SRC with the pass's writes visible to the copy.
    m_pass = r.createSceneCompatiblePass(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    m_samples = r.msaaSamples(); // thumbnails get the same anti-aliasing as the game
    makeImage(m_scratchColor, tile, colorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    makeImage(m_scratchDepth, tile, depthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
              VK_IMAGE_ASPECT_DEPTH_BIT | (r.hasStencil() ? VK_IMAGE_ASPECT_STENCIL_BIT : 0), m_samples);
    if (m_samples > 1) makeImage(m_scratchMsaa, tile, colorFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT, m_samples);
    // Finished sRGB pictures, the same bytes as the cache PNGs. The tool UI reads them as linear for an sRGB swapchain, raw
    // for a UNORM (10-bit) one.
    const VkFormat atlasFormat = r.outputEncodesSrgb() ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM;
    makeImage(m_atlas, atlas, atlasFormat, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);

    // With MSAA, attachment 2 is the resolve target (see createSceneCompatiblePass).
    std::vector<VkImageView> views = m_samples > 1 ? std::vector<VkImageView>{ m_scratchMsaa.view, m_scratchDepth.view, m_scratchColor.view }
                                                   : std::vector<VkImageView>{ m_scratchColor.view, m_scratchDepth.view };
    // The scene pass's shading-rate image (ENG-F06), when it has one: full rate for thumbnails.
    if (VkImageView rate = r.flatShadingRateView()) views.push_back(rate);
    VkFramebufferCreateInfo fb{};
    fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb.renderPass = m_pass;
    fb.attachmentCount = static_cast<uint32_t>(views.size());
    fb.pAttachments = views.data();
    fb.width = tile;
    fb.height = tile;
    fb.layers = 1;
    VK_CHECK(vkCreateFramebuffer(m_device.device(), &fb, nullptr, &m_framebuffer));

    m_uiTexture = DebugUi::addTexture(rhi::TextureRef{ rhi::VulkanCommandList::toHandle(m_atlas.view) });
    m_lighting = std::make_unique<LightingBuffer>(m_device);
    m_lighting->update(light, thumbnailCameraPosition(), glm::mat4(1.0f), thumbnailProj() * thumbnailView());
    for (uint32_t f = 0; f < frames; ++f) {
        m_readback.push_back(std::make_unique<Buffer>(m_device, hdrTileBytes() * VkDeviceSize(renders), VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                                      BufferMemory::Readback));
        m_upload.push_back(std::make_unique<Buffer>(m_device, tileBytes() * VkDeviceSize(uploads), VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                                                    BufferMemory::Upload));
    }
}

VulkanThumbnailGpu::~VulkanThumbnailGpu() {
    const VkDevice dev = m_device.device();
    DebugUi::removeTexture(m_uiTexture);
    if (m_framebuffer) vkDestroyFramebuffer(dev, m_framebuffer, nullptr);
    for (Image* img : { &m_atlas, &m_scratchColor, &m_scratchDepth, &m_scratchMsaa }) {
        if (img->view) vkDestroyImageView(dev, img->view, nullptr);
        if (img->image) vmaDestroyImage(m_device.allocator(), img->image, img->alloc);
    }
    if (m_pass) vkDestroyRenderPass(dev, m_pass, nullptr);
}

void VulkanThumbnailGpu::makeImage(Image& img, uint32_t size, VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect, uint32_t samples) {
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.extent = { size, size, 1 };
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.format = format;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ii.usage = usage;
    ii.samples = static_cast<VkSampleCountFlagBits>(samples);
    ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VK_CHECK(vmaCreateImage(m_device.allocator(), &ii, &ai, &img.image, &img.alloc, nullptr));
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = img.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange = { aspect, 0, 1, 0, 1 };
    VK_CHECK(vkCreateImageView(m_device.device(), &vi, nullptr, &img.view));
}

void VulkanThumbnailGpu::readBack(uint32_t frame, uint16_t* out, size_t tiles) {
    m_readback[frame]->download(out, size_t(hdrTileBytes()) * tiles);
}

void VulkanThumbnailGpu::atlasToTransfer(VkCommandBuffer cmd) {
    if (m_atlasInTransfer) return;
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = 0;
    b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    b.oldLayout = m_atlasReady ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = m_atlas.image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    // After last frame's tool UI reads of the atlas.
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    if (!m_atlasReady) {
        VkClearColorValue clear{};
        VkImageSubresourceRange range{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdClearColorImage(cmd, m_atlas.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clear, 1, &range);
        VkMemoryBarrier mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT };
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
        m_atlasReady = true;
    }
    m_atlasInTransfer = true;
}

void VulkanThumbnailGpu::uploadTiles(rhi::CommandList& list, uint32_t frame, const uint8_t* rgba, const TileCopy* places, size_t count) {
    if (count == 0) return;
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    m_upload[frame]->upload(rgba, size_t(tileBytes()) * count);
    std::vector<VkBufferImageCopy> copies(count);
    for (size_t i = 0; i < count; ++i) {
        VkBufferImageCopy& c = copies[i];
        c.bufferOffset = tileBytes() * i;
        c.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        c.imageOffset = { places[i].x, places[i].y, 0 };
        c.imageExtent = { m_tile, m_tile, 1 };
    }
    atlasToTransfer(cmd);
    vkCmdCopyBufferToImage(cmd, m_upload[frame]->handle(), m_atlas.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, uint32_t(copies.size()), copies.data());
}

void VulkanThumbnailGpu::renderTile(rhi::CommandList& list, uint32_t frame, uint32_t index, const std::function<void(rhi::CommandList&)>& draw) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    // The scratch target was last copied from (this frame or the one before), and with MSAA its multisampled colour was
    // last drawn: finish both before drawing over it.
    VkMemoryBarrier mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr,
                        VK_ACCESS_TRANSFER_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,
                        VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                         VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    std::array<VkClearValue, 3> clears{}; // [2]: MSAA resolve target, not cleared
    clears[0].color = { { 0.0f, 0.0f, 0.0f, 0.0f } };
    clears[1].depthStencil = { 1.0f, 0 };
    VkRenderPassBeginInfo rp{};
    rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rp.renderPass = m_pass;
    rp.framebuffer = m_framebuffer;
    rp.renderArea = { { 0, 0 }, { m_tile, m_tile } };
    rp.clearValueCount = m_samples > 1 ? 3u : 2u;
    rp.pClearValues = clears.data();
    vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);
    list.setViewport(0.0f, 0.0f, float(m_tile), float(m_tile));
    list.setScissor(0, 0, m_tile, m_tile);
    draw(list);
    vkCmdEndRenderPass(cmd);

    VkImageMemoryBarrier toCopy{};
    toCopy.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    toCopy.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    toCopy.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    toCopy.oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    toCopy.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    toCopy.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toCopy.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    toCopy.image = m_scratchColor.image;
    toCopy.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toCopy);
    VkBufferImageCopy bc{};
    bc.bufferOffset = hdrTileBytes() * index;
    bc.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    bc.imageExtent = { m_tile, m_tile, 1 };
    vkCmdCopyImageToBuffer(cmd, m_scratchColor.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, m_readback[frame]->handle(), 1, &bc);
}

void VulkanThumbnailGpu::endFrame(rhi::CommandList& list, bool rendered) {
    const VkCommandBuffer cmd = rhi::VulkanCommandList::vk(list);
    if (rendered) {
        VkMemoryBarrier toHost{ VK_STRUCTURE_TYPE_MEMORY_BARRIER, nullptr, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_HOST_READ_BIT };
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &toHost, 0, nullptr, 0, nullptr);
    }
    if (m_atlasInTransfer) {
        VkImageMemoryBarrier b{};
        b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        b.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = m_atlas.image;
        b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
        m_atlasInTransfer = false;
    }
}

} // namespace

std::unique_ptr<ThumbnailGpu> ThumbnailGpu::make(Application& app, uint32_t tile, uint32_t atlas, uint32_t renders, uint32_t uploads,
                                                 uint32_t frames, const Lighting& light, std::string* why) {
    // G939: the formats first, so a GPU without them says so instead of failing half way through the images.
    VulkanRenderer& r = app.vulkanRenderer();
    const VkPhysicalDevice gpu = app.device().physicalDevice();
    VkFormatProperties scene{}, atlasProps{};
    vkGetPhysicalDeviceFormatProperties(gpu, r.colorFormat(), &scene);
    vkGetPhysicalDeviceFormatProperties(gpu, r.outputEncodesSrgb() ? VK_FORMAT_R8G8B8A8_SRGB : VK_FORMAT_R8G8B8A8_UNORM, &atlasProps);
    ThumbnailFormatSupport support;
    support.sceneDrawn = (scene.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BIT) != 0;
    support.sceneCopiedOut = (scene.optimalTilingFeatures & VK_FORMAT_FEATURE_TRANSFER_SRC_BIT) != 0;
    support.atlasCopiedIn = (atlasProps.optimalTilingFeatures & VK_FORMAT_FEATURE_TRANSFER_DST_BIT) != 0;
    support.atlasSampled = (atlasProps.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT) != 0;
    if (std::string problem = thumbnailsUnavailableWhy(support); !problem.empty()) {
        if (why) *why = std::move(problem);
        return nullptr;
    }
    try {
        return std::make_unique<VulkanThumbnailGpu>(app, tile, atlas, renders, uploads, frames, light);
    } catch (const std::exception& e) { // VK_CHECK: out of GPU memory and the like
        if (why) *why = std::string("no thumbnails: ") + e.what();
        return nullptr;
    }
}

} // namespace khy
