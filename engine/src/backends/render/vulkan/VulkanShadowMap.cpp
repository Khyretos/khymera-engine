#include "VulkanShadowMap.h"
#include "QueueWait.h"
#include "VulkanDevice.h"
#include "VulkanCheck.h"

#include <algorithm>
#include <array>

namespace khy {


VulkanShadowMap::VulkanShadowMap(VulkanDevice& device, uint32_t resolution) : ShadowMap(resolution), m_device(device) {
    // Depth-compare sampler: each lookup in computeShadow()
    // (pbr_common.glsl, a sampler2DShadow) returns the lit fraction of
    // the 2x2 texels around it, bilinearly weighted, so a 3x3 kernel of
    // them gives a smooth 4x4-texel penumbra for the cost of 9 taps.
    // Needs linear filtering on the depth format; without it the
    // compare still works, just per texel. CLAMP_TO_BORDER with an opaque-white border color specifically:
    // a fragment whose light-space position falls outside the shadow
    // map's covered region (see computeLightViewProj's own sceneRadius
    // parameter) samples the border and reads back the maximum
    // possible depth (1.0) — which the shadow comparison in cube.frag
    // then correctly treats as "nothing recorded here is closer to the
    // light than this fragment," i.e. not in shadow, rather than an
    // arbitrary wrapped/clamped depth value that could read as
    // incorrectly shadowed or unshadowed depending on chance.
    VkSamplerCreateInfo samplerInfo{};
    samplerInfo.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    VkFormatProperties formatProps{};
    vkGetPhysicalDeviceFormatProperties(m_device.physicalDevice(), m_format, &formatProps);
    const VkFilter filter = (formatProps.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)
        ? VK_FILTER_LINEAR : VK_FILTER_NEAREST;
    samplerInfo.magFilter = filter;
    samplerInfo.minFilter = filter;
    samplerInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    samplerInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    samplerInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    samplerInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    samplerInfo.unnormalizedCoordinates = VK_FALSE;
    samplerInfo.compareEnable = VK_TRUE;
    samplerInfo.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL; // lit when the fragment is no farther than the stored depth
    samplerInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    VK_CHECK(vkCreateSampler(m_device.device(), &samplerInfo, nullptr, &m_sampler));

    // Depth-only render pass -- no color attachment at all. finalLayout
    // is SHADER_READ_ONLY directly: the render pass's own subpass
    // dependency below handles the transition, so the main color pass
    // can sample this image immediately afterward with no separate,
    // manually-recorded barrier needed in Application's own frame loop.
    VkAttachmentDescription depthAttachment{};
    depthAttachment.format = m_format;
    depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    depthAttachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkAttachmentReference depthRef{};
    depthRef.attachment = 0;
    depthRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 0;
    subpass.pDepthStencilAttachment = &depthRef;

    // Two dependencies, not one: entering the pass (external ->
    // subpass 0, so anything reading this image as a texture in a
    // *previous* frame's main pass finishes before this frame starts
    // writing depth into it) and leaving it (subpass 0 -> external, so
    // the main pass's fragment shader sampling doesn't start before
    // this depth write has actually finished).
    std::array<VkSubpassDependency, 2> dependencies{};
    dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[0].dstSubpass = 0;
    // Also after the previous frame's own depth writes: frames in flight
    // share this one image.
    dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    // Reads too: the pass that keeps the image (m_keepPass) loads it, and the depth test reads it, after the change of layout.
    dependencies[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    dependencies[1].srcSubpass = 0;
    dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    dependencies[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    dependencies[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    VkRenderPassCreateInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    renderPassInfo.attachmentCount = 1;
    renderPassInfo.pAttachments = &depthAttachment;
    renderPassInfo.subpassCount = 1;
    renderPassInfo.pSubpasses = &subpass;
    renderPassInfo.dependencyCount = static_cast<uint32_t>(dependencies.size());
    renderPassInfo.pDependencies = dependencies.data();
    VK_CHECK(vkCreateRenderPass(m_device.device(), &renderPassInfo, nullptr, &m_renderPass));
    // The same pass that keeps what the image holds (cached cascades, PF8): it starts from the layout the
    // last pass left. Compatible with m_renderPass, so the one framebuffer serves both.
    depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
    depthAttachment.initialLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VK_CHECK(vkCreateRenderPass(m_device.device(), &renderPassInfo, nullptr, &m_keepPass));

    createTarget();
}

VulkanShadowMap::~VulkanShadowMap() {
    VkDevice dev = m_device.device();
    destroyTarget();
    if (m_renderPass) vkDestroyRenderPass(dev, m_renderPass, nullptr);
    if (m_keepPass) vkDestroyRenderPass(dev, m_keepPass, nullptr);
    if (m_sampler) vkDestroySampler(dev, m_sampler, nullptr);
}

// The depth image, its view and the framebuffer: m_resolution square
// (a grid of tiles, one per view, when there are several).
void VulkanShadowMap::createTarget() {
    // Depth image — same VMA-backed creation pattern already proven in
    // SwapChain::createDepthResources(), just GPU-only depth used as a
    // sampled texture afterward rather than the swapchain's own
    // per-frame depth buffer, hence the extra SAMPLED_BIT usage flag.
    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent = { m_resolution, m_resolution, 1 };
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = m_format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo allocInfo{};
    allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;

    VK_CHECK(vmaCreateImage(m_device.allocator(), &imageInfo, &allocInfo, &m_image, &m_allocation, nullptr));

    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = m_image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = m_format;
    viewInfo.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
    VK_CHECK(vkCreateImageView(m_device.device(), &viewInfo, nullptr, &m_imageView));

    VkFramebufferCreateInfo fbInfo{};
    fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbInfo.renderPass = m_renderPass;
    fbInfo.attachmentCount = 1;
    fbInfo.pAttachments = &m_imageView;
    fbInfo.width = m_resolution;
    fbInfo.height = m_resolution;
    fbInfo.layers = 1;
    VK_CHECK(vkCreateFramebuffer(m_device.device(), &fbInfo, nullptr, &m_framebuffer));
}

void VulkanShadowMap::destroyTarget() {
    VkDevice dev = m_device.device();
    if (m_framebuffer) vkDestroyFramebuffer(dev, m_framebuffer, nullptr);
    if (m_imageView) vkDestroyImageView(dev, m_imageView, nullptr);
    if (m_image) vmaDestroyImage(m_device.allocator(), m_image, m_allocation);
    m_framebuffer = VK_NULL_HANDLE;
    m_imageView = VK_NULL_HANDLE;
    m_image = VK_NULL_HANDLE;
    m_allocation = VK_NULL_HANDLE;
    m_holdsDepth = false;
}

bool VulkanShadowMap::setTiles(uint32_t tiles) {
    const uint32_t grid = gridFor(tiles);
    const uint32_t tile = tileResolutionFor(m_baseTile, tiles);
    if (grid == m_grid && tile == m_tile) return false;
    waitDeviceIdle(m_device.device()); // frames in flight still sample the old image
    destroyTarget();
    m_grid = grid;
    m_tile = tile;
    m_resolution = m_tile * grid;
    createTarget();
    return true;
}

void VulkanShadowMap::beginTile(VkCommandBuffer cmd, uint32_t tile) {
    const uint32_t t = tile % (m_grid * m_grid);
    const uint32_t x = (t % m_grid) * m_tile;
    const uint32_t y = (t / m_grid) * m_tile;
    VkViewport viewport{ static_cast<float>(x), static_cast<float>(y), static_cast<float>(m_tile), static_cast<float>(m_tile), 0.0f, 1.0f };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{ { static_cast<int32_t>(x), static_cast<int32_t>(y) }, { m_tile, m_tile } };
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

void VulkanShadowMap::clearTile(VkCommandBuffer cmd, uint32_t tile) {
    const uint32_t t = tile % (m_grid * m_grid);
    VkClearAttachment clear{};
    clear.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    clear.clearValue.depthStencil = { 1.0f, 0 };
    VkClearRect rect{};
    rect.rect = { { static_cast<int32_t>((t % m_grid) * m_tile), static_cast<int32_t>((t / m_grid) * m_tile) }, { m_tile, m_tile } };
    rect.layerCount = 1;
    vkCmdClearAttachments(cmd, 1, &clear, 1, &rect);
}

void VulkanShadowMap::beginRenderPass(VkCommandBuffer cmd, bool keep) {
    VkClearValue clearValue{};
    clearValue.depthStencil = { 1.0f, 0 };

    VkRenderPassBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    beginInfo.renderPass = keep && m_holdsDepth ? m_keepPass : m_renderPass;
    m_holdsDepth = true;
    beginInfo.framebuffer = m_framebuffer;
    beginInfo.renderArea.offset = { 0, 0 };
    beginInfo.renderArea.extent = { m_resolution, m_resolution };
    beginInfo.clearValueCount = 1;
    beginInfo.pClearValues = &clearValue;
    vkCmdBeginRenderPass(cmd, &beginInfo, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport{ 0.0f, 0.0f, static_cast<float>(m_resolution), static_cast<float>(m_resolution), 0.0f, 1.0f };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{ { 0, 0 }, { m_resolution, m_resolution } };
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

void VulkanShadowMap::endRenderPass(VkCommandBuffer cmd) {
    vkCmdEndRenderPass(cmd);
}

} // namespace khy
