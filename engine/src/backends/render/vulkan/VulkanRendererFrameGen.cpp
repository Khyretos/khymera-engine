// kke::Renderer's FSR 3 frame generation (setFrameGeneration, ENG-F14,
// docs/RENDERING_PRINCIPLES.md "Frame generation"): the frame is tone-mapped
// into an image of its own and its overlay into another (as for a headset,
// RendererHeadset.cpp); Fsr3FrameGen makes the picture halfway from the last
// frame; both pictures get the overlay, each in a swapchain image of its
// own; the generated one is shown first.

#include "VulkanRenderer.h"

#include "Fsr2Pass.h"
#include "Fsr3FrameGen.h"
#include "Fsr3Upscaler.h"

#include "kke/DevTools.h"
#include "kke/Log.h"
#include "VulkanCheck.h"

#include <algorithm>
#include <chrono>
#include <string>

namespace kke {

namespace {

void imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to, VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                  VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

double nowMs() { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

} // namespace

void VulkanRenderer::ensureGenImage(GenImage& g, VkExtent2D extent, VkFormat format) {
    if (g.image && g.extent.width == extent.width && g.extent.height == extent.height && g.format == format) return;
    if (g.image) {
        vkDestroyImageView(m_device->device(), g.view, nullptr);
        vmaDestroyImage(m_device->allocator(), g.image, g.alloc);
    }
    g = GenImage{};
    g.extent = extent;
    g.format = format;
    VkImageCreateInfo ii{};
    ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ii.imageType = VK_IMAGE_TYPE_2D;
    ii.extent = { extent.width, extent.height, 1 };
    ii.mipLevels = 1;
    ii.arrayLayers = 1;
    ii.format = format;
    ii.tiling = VK_IMAGE_TILING_OPTIMAL;
    ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT; // written by interpolation, sampled by the composite
    ii.samples = VK_SAMPLE_COUNT_1_BIT;
    VmaAllocationCreateInfo ai{};
    ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
    VK_CHECK(vmaCreateImage(m_device->allocator(), &ii, &ai, &g.image, &g.alloc, nullptr));
    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = g.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = format;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VK_CHECK(vkCreateImageView(m_device->device(), &vi, nullptr, &g.view));
}

void VulkanRenderer::destroyFrameGen() {
    if (m_generatedFrames > 0) log::get("FSR3")->info("frame generation: {} pictures generated and shown", m_generatedFrames);
    m_frameGen.reset();
    for (GenImage& g : m_genImages) {
        if (g.view) vkDestroyImageView(m_device->device(), g.view, nullptr);
        if (g.image) vmaDestroyImage(m_device->allocator(), g.image, g.alloc);
        g = GenImage{};
    }
    for (VkSemaphore& s : m_genAvailable) {
        if (s) vkDestroySemaphore(m_device->device(), s, nullptr);
        s = VK_NULL_HANDLE;
    }
}

// endFrame() with frame generation on: the overlay pass has ended; the tone-mapped
// picture (m_eyeTargets) and the overlay (m_overlayTargets) are in PRESENT_SRC.
void VulkanRenderer::recordFrameGeneration(VkCommandBuffer cmd) {
    ensureMirror();
    const OutputTarget& picture = m_eyeTargets[m_currentFrame];
    const OutputTarget& overlay = m_overlayTargets[m_currentFrame];
    constexpr VkPipelineStageFlags kDraw = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    imageBarrier(cmd, picture.color, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_ACCESS_SHADER_READ_BIT, kDraw, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    imageBarrier(cmd, overlay.color, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
                 VK_ACCESS_SHADER_READ_BIT, kDraw, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);

    // The picture between the last frame and this one.
    bool generated = false;
    Fsr3Upscaler::Image shared[3];
    const Fsr3Upscaler* fsr3 = m_fsr2 ? m_fsr2->fsr3() : nullptr;
    if (fsr3 && fsr3->sharedImages(shared)) {
        if (!m_frameGen) m_frameGen = std::make_unique<Fsr3FrameGen>(*m_device);
        GenImage& out = m_genImages[m_currentFrame];
        ensureGenImage(out, picture.extent, picture.format);
        if (m_frameGen->ensure(shared[0].extent, picture.extent, picture.format)) {
            imageBarrier(cmd, out.image, out.fresh ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL,
                         VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
            out.fresh = false;
            Fsr3FrameGen::Dispatch d;
            d.picture = { picture.color, picture.format, picture.extent, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT };
            d.output = { out.image, out.format, out.extent, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT };
            auto image = [](const Fsr3Upscaler::Image& i) { return Fsr3FrameGen::Image{ i.image, i.format, i.extent, i.usage }; };
            d.dilatedDepth = image(shared[0]);
            d.dilatedMotion = image(shared[1]);
            d.prevDepth = image(shared[2]);
            d.frameMs = m_fsr2Camera.frameMs;
            d.nearPlane = m_fsr2Camera.nearPlane;
            d.farPlane = m_fsr2Camera.farPlane;
            d.fovYRadians = m_fsr2Camera.fovYRadians;
            d.reset = !m_frameGenWasActive;
            d.frameId = ++m_frameGenId;
            generated = m_frameGen->dispatch(cmd, d);
            imageBarrier(cmd, out.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
        }
    }
    m_frameGenWasActive = true;

    // The generated picture into a second swapchain image, shown before this frame's.
    m_genAcquired = false;
    if (generated) {
        if (!m_genAvailable[m_currentFrame]) {
            VkSemaphoreCreateInfo si{};
            si.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
            VK_CHECK(vkCreateSemaphore(m_device->device(), &si, nullptr, &m_genAvailable[m_currentFrame]));
        }
        const VkResult r = vkAcquireNextImageKHR(m_device->device(), m_swapChain->handle(), UINT64_MAX, m_genAvailable[m_currentFrame], VK_NULL_HANDLE,
                                                 &m_genImageIndex);
        if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) {
            const GenImage& out = m_genImages[m_currentFrame];
            drawMirror(cmd, m_swapChain->framebuffer(m_genImageIndex), 2, out.view, VK_IMAGE_LAYOUT_GENERAL, out.extent);
            m_genAcquired = true;
            if (m_generatedFrames++ == 0) log::get("FSR3")->info("frame generation: the first generated picture is on its way to the screen");
        }
    }
    // This frame's own picture. KKE_FRAME_GENERATION_VIEW=generated (developer builds) puts the generated one
    // there too, so screenshots and the frame tap see what interpolation made.
    static const bool showGenerated = [] {
        const char* v = dev::env("KKE_FRAME_GENERATION_VIEW");
        return v && std::string(v) == "generated";
    }();
    if (showGenerated && generated) {
        const GenImage& out = m_genImages[m_currentFrame];
        drawMirror(cmd, m_swapChain->framebuffer(m_currentImageIndex), 0, out.view, VK_IMAGE_LAYOUT_GENERAL, out.extent);
    } else {
        drawMirror(cmd, m_swapChain->framebuffer(m_currentImageIndex), 0, picture.colorView, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, picture.extent);
    }
    imageBarrier(cmd, picture.color, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_SHADER_READ_BIT, 0,
                 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
    imageBarrier(cmd, overlay.color, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_PRESENT_SRC_KHR, VK_ACCESS_SHADER_READ_BIT, 0,
                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT);
}

// Between the generated picture's present and this frame's: nothing to wait
// for. With vsync each present takes its own refresh, so the two pictures
// are shown evenly at the display's rate; a wait here would hold up the next
// frame by as long (it can only be hidden by presenting from a thread of its
// own, as AMD's swapchain does). Without vsync the two arrive close together.
void VulkanRenderer::pacePresent() {
    const double now = nowMs();
    if (m_lastPresentMs > 0.0) m_presentIntervalMs = m_presentIntervalMs * 0.9 + (now - m_lastPresentMs) * 0.1;
    m_lastPresentMs = now;
}

} // namespace kke
