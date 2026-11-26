// kke::Renderer's headset output (setHeadsetOutput, docs/XR.md): the eyes
// drawn at the headset's own size into an image of their own, the overlay
// (HUDs, menus) into a transparent window-sized image, and the window
// showing both. kke::XrModule copies the eyes and the overlay into the
// headset from the frame tap.

#include "VulkanPipeline.h"
#include "VulkanRenderer.h"
#include "QueueWait.h"

#include "kke/Pipeline.h"
#include "VulkanCheck.h"

#include <algorithm>
#include <array>

namespace kke {

namespace {

void fullViewport(VkCommandBuffer cmd, VkExtent2D e) {
    VkViewport viewport{ 0.0f, 0.0f, static_cast<float>(e.width), static_cast<float>(e.height), 0.0f, 1.0f };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{ { 0, 0 }, e };
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

// Both images were left in PRESENT_SRC by the passes that drew them.
void toShaderRead(VkCommandBuffer cmd, VkImage image, bool back) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = back ? VK_ACCESS_SHADER_READ_BIT : VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    b.dstAccessMask = back ? 0 : VK_ACCESS_SHADER_READ_BIT;
    b.oldLayout = back ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    b.newLayout = back ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    // The frame tap may have just copied out of it (the headset's copy).
    vkCmdPipelineBarrier(cmd,
                         back ? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
                              : VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_TRANSFER_BIT,
                         back ? VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT : VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
}

} // namespace

void VulkanRenderer::setHeadsetOutput(VkExtent2D extent) {
    if (extent.width == m_headsetExtent.width && extent.height == m_headsetExtent.height) return;
    // Frames in flight may still draw into the old targets.
    waitDeviceIdle(m_device->device());
    destroyHeadsetOutput();
    m_headsetExtent = extent.width > 0 && extent.height > 0 ? extent : VkExtent2D{};
    m_headsetSize = { m_headsetExtent.width, m_headsetExtent.height };
    // The scene targets follow renderExtent(), which follows this.
    for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) m_sceneTargets[i].extent = {};
}

void VulkanRenderer::destroyOutputTarget(OutputTarget& t) {
    VkDevice dev = m_device->device();
    if (t.framebuffer) vkDestroyFramebuffer(dev, t.framebuffer, nullptr);
    if (t.colorView) vkDestroyImageView(dev, t.colorView, nullptr);
    if (t.depthView) vkDestroyImageView(dev, t.depthView, nullptr);
    if (t.color) vmaDestroyImage(m_device->allocator(), t.color, t.colorAlloc);
    if (t.depth) vmaDestroyImage(m_device->allocator(), t.depth, t.depthAlloc);
    t = OutputTarget{};
}

void VulkanRenderer::destroyHeadsetOutput() {
    VkDevice dev = m_device->device();
    for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) {
        destroyOutputTarget(m_eyeTargets[i]);
        destroyOutputTarget(m_overlayTargets[i]);
    }
    m_mirrorPipeline.reset();
    m_mirrorFormat = VK_FORMAT_UNDEFINED;
    if (m_mirrorPool) vkDestroyDescriptorPool(dev, m_mirrorPool, nullptr);
    if (m_mirrorSetLayout) vkDestroyDescriptorSetLayout(dev, m_mirrorSetLayout, nullptr);
    m_mirrorPool = VK_NULL_HANDLE;
    m_mirrorSetLayout = VK_NULL_HANDLE;
    for (auto& sets : m_mirrorSets) sets[0] = sets[1] = sets[2] = sets[3] = VK_NULL_HANDLE;
}

// Only this frame slot's targets are touched, and beginFrame() waited on
// its fence. A size or format change (the window resized, the swapchain
// remade) makes them again.
void VulkanRenderer::ensureOutputTarget(OutputTarget& t, VkExtent2D extent) {
    const VkFormat format = m_swapChain->imageFormat();
    if (t.framebuffer && t.extent.width == extent.width && t.extent.height == extent.height && t.format == format) return;
    destroyOutputTarget(t);
    t.extent = extent;
    t.format = format;
    auto makeImage = [&](VkFormat f, VkImageUsageFlags usage, VkImageAspectFlags aspect, VkImage& image, VmaAllocation& alloc,
                         VkImageView& view) {
        VkImageCreateInfo ii{};
        ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.extent = { extent.width, extent.height, 1 };
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.format = f;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ii.usage = usage;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VK_CHECK(vmaCreateImage(m_device->allocator(), &ii, &ai, &image, &alloc, nullptr));
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = f;
        vi.subresourceRange = { aspect, 0, 1, 0, 1 };
        VK_CHECK(vkCreateImageView(m_device->device(), &vi, nullptr, &view));
    };
    // Copied into the headset (TRANSFER_SRC), sampled by the window's
    // mirror, and the overlay's also read and written by the UI's layers.
    makeImage(format,
              VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
                  VK_IMAGE_USAGE_TRANSFER_DST_BIT,
              VK_IMAGE_ASPECT_COLOR_BIT, t.color, t.colorAlloc, t.colorView);
    makeImage(m_swapChain->depthFormat(), VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,
              VK_IMAGE_ASPECT_DEPTH_BIT | (m_swapChain->hasStencil() ? VK_IMAGE_ASPECT_STENCIL_BIT : 0), t.depth, t.depthAlloc,
              t.depthView);
    const std::array<VkImageView, 2> views{ t.colorView, t.depthView };
    VkFramebufferCreateInfo fb{};
    fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb.renderPass = m_swapChain->renderPass(); // so every pipeline made for the window draws here too
    fb.attachmentCount = static_cast<uint32_t>(views.size());
    fb.pAttachments = views.data();
    fb.width = extent.width;
    fb.height = extent.height;
    fb.layers = 1;
    VK_CHECK(vkCreateFramebuffer(m_device->device(), &fb, nullptr, &t.framebuffer));
}

// The tone map into the eyes' image, then the overlay's pass opened on its
// transparent image for whatever draws over the frame.
void VulkanRenderer::beginHeadsetOverlay(VkCommandBuffer cmd) {
    OutputTarget& eyes = m_eyeTargets[m_currentFrame];
    OutputTarget& overlay = m_overlayTargets[m_currentFrame];
    ensureOutputTarget(eyes, offscreenExtent());
    ensureOutputTarget(overlay, m_swapChain->extent());

    std::array<VkClearValue, 2> clear{};
    clear[1].depthStencil = { 1.0f, 0 };
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = m_swapChain->renderPass();
    info.framebuffer = eyes.framebuffer;
    info.renderArea = { { 0, 0 }, eyes.extent };
    info.clearValueCount = static_cast<uint32_t>(clear.size());
    info.pClearValues = clear.data();
    vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
    fullViewport(cmd, eyes.extent);
    drawPostPass(cmd);
    vkCmdEndRenderPass(cmd);

    clear[0].color = { { 0.0f, 0.0f, 0.0f, 0.0f } }; // transparent where nothing is drawn
    info.framebuffer = overlay.framebuffer;
    info.renderArea = { { 0, 0 }, overlay.extent };
    vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
    fullViewport(cmd, overlay.extent);
}

namespace {
struct MirrorPush {
    float opaque;
};
} // namespace

VkExtent2D VulkanRenderer::offscreenExtent() const { return headsetOutput() ? m_headsetExtent : m_swapChain->extent(); }

// The window's composite pipeline and its descriptor sets (four a frame slot:
// the picture and its overlay, frame generation's picture and its overlay).
void VulkanRenderer::ensureMirror() {
    VkDevice dev = m_device->device();
    if (!m_mirrorSetLayout) {
        VkDescriptorSetLayoutBinding binding{ 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
        VkDescriptorSetLayoutCreateInfo li{};
        li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        li.bindingCount = 1;
        li.pBindings = &binding;
        VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &m_mirrorSetLayout));
        VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4 * kMaxFramesInFlight };
        VkDescriptorPoolCreateInfo pi{};
        pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pi.maxSets = 4 * kMaxFramesInFlight;
        pi.poolSizeCount = 1;
        pi.pPoolSizes = &size;
        VK_CHECK(vkCreateDescriptorPool(dev, &pi, nullptr, &m_mirrorPool));
        std::array<VkDescriptorSetLayout, size_t{4} * kMaxFramesInFlight> layouts;
        layouts.fill(m_mirrorSetLayout);
        std::array<VkDescriptorSet, size_t{4} * kMaxFramesInFlight> sets{};
        VkDescriptorSetAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        ai.descriptorPool = m_mirrorPool;
        ai.descriptorSetCount = static_cast<uint32_t>(sets.size());
        ai.pSetLayouts = layouts.data();
        VK_CHECK(vkAllocateDescriptorSets(dev, &ai, sets.data()));
        for (uint32_t i = 0; i < kMaxFramesInFlight; ++i)
            for (uint32_t k = 0; k < 4; ++k) m_mirrorSets[i][k] = sets[4 * i + k];
    }
    if (!m_mirrorPipeline || m_mirrorFormat != m_swapChain->imageFormat()) {
        if (m_mirrorPipeline) retire(std::move(m_mirrorPipeline));
        PipelineConfig config;
        config.useVertexInput = false;
        config.cullMode = rhi::CullMode::None;
        config.depthTestEnable = false;
        config.depthWriteEnable = false;
        config.blendEnable = true;
        config.premultipliedAlpha = true; // the picture writes alpha 1, so blending only changes the overlay
        config.pushConstantRange = { rhi::kFragment, 0, sizeof(MirrorPush) };
        m_mirrorPipeline = vk::makePipeline(*m_device, m_swapChain->renderPass(), "shaders/rml_fullscreen.vert.spv",
                                                      "shaders/xr_mirror.frag.spv", config, { &m_mirrorSetLayout, 1 });
        m_mirrorFormat = m_swapChain->imageFormat();
    }
}

void VulkanRenderer::drawMirror(VkCommandBuffer cmd, VkFramebuffer framebuffer, uint32_t pictureSet, VkImageView picture, VkImageLayout layout,
                          VkExtent2D pictureExtent) {
    const OutputTarget& overlay = m_overlayTargets[m_currentFrame];
    const std::array<VkDescriptorImageInfo, 2> images{ { { m_postSampler, picture, layout },
                                                         { m_postSampler, overlay.colorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } } };
    const VkDescriptorSet sets[2] = { m_mirrorSets[m_currentFrame][pictureSet], m_mirrorSets[m_currentFrame][pictureSet + 1] };
    std::array<VkWriteDescriptorSet, 2> w{};
    for (uint32_t i = 0; i < 2; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = sets[i];
        w[i].dstBinding = 0;
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[i].pImageInfo = &images[i];
    }
    vkUpdateDescriptorSets(m_device->device(), static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);

    std::array<VkClearValue, 2> clear{};
    clear[0].color = { { 0.0f, 0.0f, 0.0f, 1.0f } };
    clear[1].depthStencil = { 1.0f, 0 };
    const VkExtent2D full = m_swapChain->extent();
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = m_swapChain->renderPass();
    info.framebuffer = framebuffer;
    info.renderArea = { { 0, 0 }, full };
    info.clearValueCount = static_cast<uint32_t>(clear.size());
    info.pClearValues = clear.data();
    vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
    vk::bind(cmd, *m_mirrorPipeline);

    // The picture, as large as fits with its own shape (the headset's eyes; frame generation's fills the window).
    const float scale = std::min(static_cast<float>(full.width) / static_cast<float>(pictureExtent.width),
                                 static_cast<float>(full.height) / static_cast<float>(pictureExtent.height));
    const float w0 = static_cast<float>(pictureExtent.width) * scale, h0 = static_cast<float>(pictureExtent.height) * scale;
    VkViewport vp{ (static_cast<float>(full.width) - w0) * 0.5f, (static_cast<float>(full.height) - h0) * 0.5f, w0, h0, 0.0f, 1.0f };
    vkCmdSetViewport(cmd, 0, 1, &vp);
    VkRect2D scissor{ { 0, 0 }, full };
    vkCmdSetScissor(cmd, 0, 1, &scissor);
    MirrorPush push{ 1.0f };
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk::layout(*m_mirrorPipeline), 0, 1, &sets[0], 0, nullptr);
    vkCmdPushConstants(cmd, vk::layout(*m_mirrorPipeline), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);

    // The overlay, over the whole window.
    fullViewport(cmd, full);
    push.opaque = 0.0f;
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk::layout(*m_mirrorPipeline), 0, 1, &sets[1], 0, nullptr);
    vkCmdPushConstants(cmd, vk::layout(*m_mirrorPipeline), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    vkCmdEndRenderPass(cmd);
}

// The window while the headset plays: the eyes fitted in (black bars where
// the shapes differ), the overlay over the whole window.
void VulkanRenderer::drawHeadsetMirror(VkCommandBuffer cmd) {
    ensureMirror();
    const OutputTarget& eyes = m_eyeTargets[m_currentFrame];
    const OutputTarget& overlay = m_overlayTargets[m_currentFrame];
    toShaderRead(cmd, eyes.color, false);
    toShaderRead(cmd, overlay.color, false);
    drawMirror(cmd, m_swapChain->framebuffer(m_currentImageIndex), 0, eyes.colorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, eyes.extent);
    toShaderRead(cmd, eyes.color, true);
    toShaderRead(cmd, overlay.color, true);
}

} // namespace kke
