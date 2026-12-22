// Credit: see khy/Smaa.h (SMAA); FXAA: see shaders/fxaa.comp.
#include "VulkanPipeline.h"
#include "DrawSkip.h"
#include "VulkanRenderer.h"
#include "VulkanCommandList.h"
#include "QueueWait.h"
#include "khy/ResourceGovernor.h"
#include "khy/Profiler.h"
#include <unordered_map>
#include "khy/Log.h"

#include "BloomPass.h"
#include "ColorLutTexture.h"
#include "DepthMapPass.h"
#include "ShadingRatePass.h"
#include "DofPass.h"
#include "MotionBlurPass.h"
#include "SmaaPass.h"
#include "FxaaPass.h"
#include "TaaPass.h"
#include "Fsr2Pass.h"
#include "Fsr3Upscaler.h"
#include "Fsr3FrameGen.h"

#include <cmath>
#include "khy/Window.h"
#include "khy/Pipeline.h"
#include "VulkanCheck.h"
#include "VulkanSurface.h"

#include <algorithm>
#include <cstdlib>
#include <array>
#include <exception>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace khy {

VulkanRenderer::VulkanRenderer(Window& window) : m_window(window) {
#if KHY_ENABLE_VALIDATION
    bool wantValidation = true;
#else
    bool wantValidation = false;
#endif
    m_device = std::make_unique<VulkanDevice>(window, wantValidation);
    m_swapChain = std::make_unique<SwapChain>(*m_device, window);

    createCommandBuffers();
    createSyncObjects();
    createQueryPools();
    createScenePass();
    createPostPass();
    setClearColor(m_clearSrgb);
}

VulkanRenderer::~VulkanRenderer() {
    waitDeviceIdle(m_device->device());
    m_retired.releaseAll();
    if (!m_windowOutputs.empty()) {
        m_device->flushDeferred(); // their old swapchains go before their surfaces
        for (auto& w : m_windowOutputs) destroyWindowOutput(*w);
        m_windowOutputs.clear();
    }
    m_smaa.reset();
    m_fxaa.reset();
    m_bloom.reset();
    m_lutTexture.reset();
    m_identityLut.reset();
    m_taa.reset();
    m_fsr2.reset();
    m_dof.reset();
    m_motionBlur.reset();
    m_depthMap.reset();
    for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) destroySceneTarget(i);
    m_shadingRatePass.reset(); // after the framebuffers that hold its images
    destroyHeadsetOutput();
    destroyFrameGen();
    destroyPostPass();
    if (m_scenePass) vkDestroyRenderPass(m_device->device(), m_scenePass, nullptr);
    if (m_scenePassSplit) vkDestroyRenderPass(m_device->device(), m_scenePassSplit, nullptr);
    if (m_scenePassResume) vkDestroyRenderPass(m_device->device(), m_scenePassResume, nullptr);
    if (m_scenePassResumeKeep) vkDestroyRenderPass(m_device->device(), m_scenePassResumeKeep, nullptr);
    for (VkSemaphore s : m_renderFinished) vkDestroySemaphore(m_device->device(), s, nullptr);
    for (int i = 0; i < kMaxFramesInFlight; ++i) {
        vkDestroySemaphore(m_device->device(), m_imageAvailable[static_cast<size_t>(i)], nullptr);
        vkDestroyFence(m_device->device(), m_inFlightFences[static_cast<size_t>(i)], nullptr);
        vkDestroyQueryPool(m_device->device(), m_timestampPools[static_cast<size_t>(i)], nullptr);
    }
}

void VulkanRenderer::createCommandBuffers() {
    m_commandBuffers.resize(kMaxFramesInFlight);

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = m_device->commandPool();
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = static_cast<uint32_t>(m_commandBuffers.size());

    VK_CHECK(vkAllocateCommandBuffers(m_device->device(), &allocInfo, m_commandBuffers.data()));
}

void VulkanRenderer::createSyncObjects() {
    m_imageAvailable.resize(kMaxFramesInFlight);
    m_inFlightFences.resize(kMaxFramesInFlight);

    VkSemaphoreCreateInfo semInfo{};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    for (size_t i = 0; i < size_t{kMaxFramesInFlight}; ++i) {
        VK_CHECK(vkCreateSemaphore(m_device->device(), &semInfo, nullptr, &m_imageAvailable[i]));
        VK_CHECK(vkCreateFence(m_device->device(), &fenceInfo, nullptr, &m_inFlightFences[i]));
    }
}

int VulkanRenderer::beginGpuZone(uint32_t profilerId) {
    if (!m_recording || m_device->timestampPeriodNs() <= 0.0) return -1;
    std::vector<uint32_t>& ids = m_gpuZoneIds[m_currentFrame];
    if (ids.size() >= kMaxGpuZones) return -1;
    const int zone = static_cast<int>(ids.size());
    ids.push_back(profilerId);
    // Bottom of pipe at both ends: the start is when the work before the zone is done, so a zone
    // holds only its own work. (A top-of-pipe start also holds the GPU finishing earlier draws,
    // which made a module that draws nothing look like 1.5 ms.)
    vkCmdWriteTimestamp(m_commandBuffers[m_currentFrame], VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, m_timestampPools[m_currentFrame],
                        2 + 2 * static_cast<uint32_t>(zone));
    return zone;
}

void VulkanRenderer::endGpuZone(int zone) {
    if (zone < 0 || !m_recording || static_cast<size_t>(zone) >= m_gpuZoneIds[m_currentFrame].size()) return;
    vkCmdWriteTimestamp(m_commandBuffers[m_currentFrame], VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, m_timestampPools[m_currentFrame],
                        3 + 2 * static_cast<uint32_t>(zone));
}

// The slot's zones, now that its fence says the GPU is done with them.
void VulkanRenderer::collectGpuZones(uint32_t slot) {
    const std::vector<uint32_t>& ids = m_gpuZoneIds[slot];
    if (ids.empty()) return;
    // [frame start, frame end, zone 0 begin, zone 0 end, ...]; a zone whose end was never written reads as not available.
    std::vector<uint64_t> values((2 + 2 * ids.size()) * 2);
    const VkResult r = vkGetQueryPoolResults(m_device->device(), m_timestampPools[slot], 0, static_cast<uint32_t>(2 + 2 * ids.size()),
                                             values.size() * sizeof(uint64_t), values.data(), 2 * sizeof(uint64_t),
                                             VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WITH_AVAILABILITY_BIT);
    if (r != VK_SUCCESS && r != VK_NOT_READY) return;
    auto at = [&](size_t q, uint64_t& v) {
        v = values[2 * q];
        return values[2 * q + 1] != 0;
    };
    uint64_t frameStart = 0;
    if (!at(0, frameStart)) return;
    const double periodNs = m_device->timestampPeriodNs();
    Profiler& p = Profiler::get();
    for (size_t i = 0; i < ids.size(); ++i) {
        uint64_t b = 0, e = 0;
        if (!at(2 + 2 * i, b) || !at(3 + 2 * i, e) || e < b) continue;
        const double durUs = static_cast<double>(e - b) * periodNs / 1000.0;
        p.addGpuTime(ids[i], durUs / 1000.0);
        p.gpuZone(ids[i], m_submitUs[slot] + (b >= frameStart ? static_cast<double>(b - frameStart) * periodNs / 1000.0 : 0.0), durUs);
    }
    m_gpuZoneIds[slot].clear();
}

void VulkanRenderer::createQueryPools() {
    m_timestampPools.resize(kMaxFramesInFlight);
    m_timestampPoolHasData.assign(kMaxFramesInFlight, false);

    VkQueryPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    poolInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
    poolInfo.queryCount = 2 + 2 * kMaxGpuZones; // 0 = frame start, 1 = frame end, then begin/end of each GPU zone
    m_gpuZoneIds.assign(kMaxFramesInFlight, {});
    m_submitUs.assign(kMaxFramesInFlight, 0.0);

    for (size_t i = 0; i < size_t{kMaxFramesInFlight}; ++i) {
        VK_CHECK(vkCreateQueryPool(m_device->device(), &poolInfo, nullptr, &m_timestampPools[i]));
    }
}

// One "rendering done" semaphore per swapchain image, not per frame in flight: the
// presentation that waits on it may still hold it when the next frame comes round,
// but the image it presents can't be acquired again until that presentation is done
// (VUID-vkQueueSubmit-pSignalSemaphores-00067). Made as images first show up.
VkSemaphore VulkanRenderer::renderFinished(uint32_t image) {
    while (m_renderFinished.size() <= image) {
        VkSemaphoreCreateInfo semInfo{};
        semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkSemaphore s = VK_NULL_HANDLE;
        VK_CHECK(vkCreateSemaphore(m_device->device(), &semInfo, nullptr, &s));
        m_renderFinished.push_back(s);
    }
    return m_renderFinished[image];
}

void VulkanRenderer::recreateSwapChain() {
    // A minimised window is 0 x 0 on Windows, and nothing can be made at that size: the old swapchain stays until there is one.
    if (const VkExtent2D size = m_swapChain->surfaceSize(); !surfaceDrawable(size.width, size.height)) {
        m_recreatePending = true;
        return;
    }
    m_swapChain->recreate();
    // A presentation on the old swapchain may still wait on a "rendering done" semaphore: the new images get new ones, and these go
    // when the device's deferred list says the old presentations are done (task 123: no stop of the GPU for a resize).
    if (!m_renderFinished.empty()) {
        std::vector<VkSemaphore> old;
        old.swap(m_renderFinished);
        VkDevice dev = m_device->device();
        m_device->deferDestroy([movedOld = std::move(old), dev] {
            for (VkSemaphore s : movedOld) vkDestroySemaphore(dev, s, nullptr);
        });
    }
}

void VulkanRenderer::enableCapture() {
    if (m_swapChain->readable()) return;
    m_swapChain->setReadable(true);
    m_recreatePending = true;
}

bool VulkanRenderer::canCapture() const { return m_swapChain->readable() && capturableFormat(m_swapChain->imageFormat()); }

OverlayTarget VulkanRenderer::overlayTarget() const {
    OverlayTarget t;
    if (headsetOutput() || m_frameGenActive) {
        // The overlay has an image of its own (setHeadsetOutput).
        const OutputTarget& o = m_overlayTargets[m_currentFrame];
        t.image = o.color;
        t.framebuffer = o.framebuffer;
        t.resumePass = m_swapChain->overlayPass();
        t.colorFormat = m_swapChain->imageFormat();
        t.depthFormat = m_swapChain->depthFormat();
        t.extent = m_swapChain->extent();
        t.readable = true;
        return t;
    }
    t.image = m_swapChain->image(m_currentImageIndex);
    t.framebuffer = m_swapChain->framebuffer(m_currentImageIndex);
    t.resumePass = m_swapChain->overlayPass();
    t.colorFormat = m_swapChain->imageFormat();
    t.depthFormat = m_swapChain->depthFormat();
    t.extent = m_swapChain->extent();
    t.readable = m_swapChain->readable();
    return t;
}

OverlayTarget VulkanRenderer::windowOverlayTarget(int windowId) const {
    OverlayTarget t;
    for (const auto& wp : m_windowOutputs) {
        const WindowOutput& w = *wp;
        if (w.id != windowId || !w.acquired || !w.swapChain) continue;
        t.image = w.swapChain->image(w.imageIndex);
        t.framebuffer = w.swapChain->framebuffer(w.imageIndex);
        t.resumePass = w.swapChain->overlayPass();
        t.colorFormat = w.swapChain->imageFormat();
        t.depthFormat = w.swapChain->depthFormat();
        t.extent = w.swapChain->extent();
        t.readable = false; // captures and backdrop filters read the main window only
        break;
    }
    return t;
}

// After the frame's last pass: the swapchain image is in PRESENT_SRC.
// Copy it to this slot's readback buffer and put it back for presenting.
void VulkanRenderer::recordCapture(VkCommandBuffer cmd) {
    const uint64_t tag = m_captureRequests.front();
    m_captureRequests.erase(m_captureRequests.begin());
    if (!canCapture()) return; // not readable (yet, or on this device): the request is dropped
    CaptureSlot& slot = m_captureSlots[m_currentFrame];
    const VkExtent2D e = m_swapChain->extent();
    const VkDeviceSize size = VkDeviceSize(e.width) * e.height * 4;
    if (!slot.buffer || slot.size < size) {
        m_device->retire(std::move(slot.buffer)); // a window that grew: the smaller one may still be in a frame in flight
        slot.buffer = std::make_unique<Buffer>(*m_device, size, VK_BUFFER_USAGE_TRANSFER_DST_BIT, BufferMemory::Readback);
        slot.size = size;
    }
    slot.extent = e;
    slot.format = m_swapChain->imageFormat();
    slot.tag = tag;
    slot.pending = true;

    const auto image = m_swapChain->image(m_currentImageIndex);
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    b.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    b.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);

    // The slot's buffer was written by an earlier capture and read by the
    // host since: both finish before this copy overwrites it.
    VkBufferMemoryBarrier reuse{};
    reuse.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    reuse.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT | VK_ACCESS_HOST_READ_BIT;
    reuse.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    reuse.srcQueueFamilyIndex = reuse.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    reuse.buffer = slot.buffer->handle();
    reuse.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT | VK_PIPELINE_STAGE_HOST_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr,
                         1, &reuse, 0, nullptr);

    VkBufferImageCopy copy{};
    copy.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
    copy.imageExtent = { e.width, e.height, 1 };
    vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, slot.buffer->handle(), 1, &copy);

    b.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    b.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    b.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    b.dstAccessMask = 0;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &b);
    // The host reads the buffer after the fence; make the copy visible to it.
    VkBufferMemoryBarrier hb{};
    hb.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
    hb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    hb.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
    hb.srcQueueFamilyIndex = hb.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    hb.buffer = slot.buffer->handle();
    hb.size = VK_WHOLE_SIZE;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 0, nullptr, 1, &hb, 0, nullptr);
}

void VulkanRenderer::collectCapture(uint32_t frame) {
    CaptureSlot& slot = m_captureSlots[frame];
    if (!slot.pending) return;
    slot.pending = false;
    if (!capturableFormat(slot.format)) return;
    const auto started = std::chrono::steady_clock::now(); // determinism: ok (times the copy for the frame-rate readout)
    FrameCapture c;
    c.tag = slot.tag;
    c.width = slot.extent.width;
    c.height = slot.extent.height;
    std::vector<uint8_t> raw(size_t(c.width) * c.height * 4);
    slot.buffer->download(raw.data(), raw.size());
    c.rgba.resize(raw.size());
    captureToRgba8(raw.data(), size_t(c.width) * c.height, slot.format, c.rgba.data());
    if (m_deepCapture && deepCaptureFormat(slot.format)) {
        c.rgb16.resize(size_t(c.width) * c.height * 3);
        captureToRgb16(raw.data(), size_t(c.width) * c.height, slot.format, c.rgb16.data());
    }
    m_captured.push_back(std::move(c));
    m_captureSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
}

void VulkanRenderer::setVSync(bool vsync) {
    if (vsync == m_swapChain->vsync()) return;
    m_swapChain->setVSync(vsync);
    m_recreatePending = true;
    for (auto& w : m_windowOutputs) { // the extra windows wait for their screens the same way
        w->swapChain->setVSync(vsync);
        w->recreate = true;
    }
}

bool VulkanRenderer::vsync() const { return m_swapChain->vsync(); }

bool VulkanRenderer::nothingToDrawInto() const {
    const bool minimised = m_window.minimized();
    int w = 0, h = 0;
    m_window.surfaceSize(w, h); // empty on Windows while minimised and in the first frame after the restore
    if (w <= 0 || h <= 0) return true;
    if (!minimised && !m_recreatePending) return false; // the usual frame asks the driver nothing
    const VkExtent2D size = m_swapChain->surfaceSize();
    return skipDrawing(minimised, !m_captureRequests.empty() || headsetOutput() || canvasActive(), size.width, size.height);
}

void VulkanRenderer::finishEarlierFrames() {
    KHY_PROFILE_SCOPE("wait: GPU frame fence");
    vkWaitForFences(m_device->device(), static_cast<uint32_t>(m_inFlightFences.size()), m_inFlightFences.data(), VK_TRUE, UINT64_MAX);
    m_device->sweepDeferred();
    m_retired.releaseCompleted(m_recordedFrames); // every recorded frame is done
    constexpr uint32_t slots = kMaxFramesInFlight;
    for (uint32_t i = 0; i < slots; ++i) collectCapture((m_currentFrame + i) % slots); // oldest first
}

bool VulkanRenderer::beginFrame() {
    if (nothingToDrawInto()) {
        finishEarlierFrames();
        return false;
    }
    if (m_recreatePending) {
        m_recreatePending = false;
        recreateSwapChain();
    }
    {
        // Split out of "engine: begin frame" so a capture says which wait is long (the frame slot's GPU work, or the present).
        KHY_PROFILE_SCOPE("wait: GPU frame fence");
        // After a frame that was given up (the window changed size) every slot: the deferred list counts frames begun, and one that
        // submitted nothing gave the GPU no time.
        if (m_frameGivenUp) vkWaitForFences(m_device->device(), static_cast<uint32_t>(m_inFlightFences.size()), m_inFlightFences.data(), VK_TRUE, UINT64_MAX);
        else vkWaitForFences(m_device->device(), 1, &m_inFlightFences[m_currentFrame], VK_TRUE, UINT64_MAX);
        m_frameGivenUp = false;
    }
    m_device->sweepDeferred(); // views and images dropped a few frames ago, now unused
    m_occlusionReadThisFrame = false; // this slot's depth map is finished now: occlusionMap() reads it
    collectCapture(m_currentFrame); // the fence says this slot's copy is done

    // The fence wait above guarantees this frame slot's prior GPU work (if
    // any) has fully completed, so reading its timestamp results here can't
    // stall — this is last frame's timing, not this one's.
    if (m_timestampPoolHasData[m_currentFrame]) {
        uint64_t timestamps[2];
        VkResult qr = vkGetQueryPoolResults(
            m_device->device(), m_timestampPools[m_currentFrame], 0, 2,
            sizeof(timestamps), timestamps, sizeof(uint64_t),
            VK_QUERY_RESULT_64_BIT);
        if (qr == VK_SUCCESS) {
            double periodNs = m_device->timestampPeriodNs();
            m_lastGpuFrameTimeMs = static_cast<float>((static_cast<double>(timestamps[1] - timestamps[0])) * periodNs / 1'000'000.0);
            Profiler::get().setGpuFrameMs(static_cast<double>(m_lastGpuFrameTimeMs));
        }
        collectGpuZones(m_currentFrame);
        m_timestampPoolHasData[m_currentFrame] = false; // read once, even if this frame goes no further
    }

    VkResult result;
    {
        KHY_PROFILE_SCOPE("wait: swapchain image (present/vsync)");
        result = vkAcquireNextImageKHR(
            m_device->device(), m_swapChain->handle(), UINT64_MAX,
            m_imageAvailable[m_currentFrame], VK_NULL_HANDLE, &m_currentImageIndex);
    }

    if (result == VK_ERROR_OUT_OF_DATE_KHR) {
        recreateSwapChain();
        m_frameGivenUp = true;
        return false;
    }
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        throw std::runtime_error("failed to acquire swapchain image");
    }
    acquireWindowOutputs(); // the extra windows' images, never waited for (G640)

    vkResetFences(m_device->device(), 1, &m_inFlightFences[m_currentFrame]);
    m_frameGenActive = m_genAcquired = false; // beginOverlayPass() decides for this frame

    // This slot's fence covered frame m_recordedFrames - 1 (the previous
    // use of this slot, kMaxFramesInFlight frames ago); queue order means
    // everything before it is done too. Frames are numbered from 1.
    ++m_recordedFrames;
    if (m_recordedFrames > kMaxFramesInFlight) m_retired.releaseCompleted(m_recordedFrames - kMaxFramesInFlight);

    VkCommandBuffer cmd = m_commandBuffers[m_currentFrame];
    vkResetCommandBuffer(cmd, 0);

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    VK_CHECK(vkBeginCommandBuffer(cmd, &beginInfo));

    vkCmdResetQueryPool(cmd, m_timestampPools[m_currentFrame], 0, 2 + 2 * kMaxGpuZones);
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, m_timestampPools[m_currentFrame], 0);
    m_timestampPoolHasData[m_currentFrame] = true;
    m_gpuZoneIds[m_currentFrame].clear();
    m_recording = true;

    return true;
}

// "Automatic" never picks FSR 2 or 3.1 on an Android phone: with MSAA off, FSR 3.1 grew an Adreno 730's graphics memory to 3.4 GB in a
// minute (G459, one context, so the growth is in the FFX Vulkan backend) and the system killed the game. Chosen by hand it still works.
bool VulkanRenderer::autoMayBeTemporal() const {
#ifdef __ANDROID__
    return false;
#else
    return true;
#endif
}

bool VulkanRenderer::fsr2Wanted() const {
    // Auto: the newest temporal upscaler that runs here (models write their
    // own motion vectors, so a followed character doesn't smear): FSR 3.1,
    // else FSR 2, else FSR 1.
    const bool temporal = m_upscaler == Upscaler::Fsr3 || m_upscaler == Upscaler::Fsr2 || (m_upscaler == Upscaler::Auto && autoMayBeTemporal());
    return temporal && scaled() && m_msaa <= 1 && Fsr2Pass::exists() && (!m_fsr2Failed || useFsr3());
}

bool VulkanRenderer::useFsr3() const {
    return (m_upscaler == Upscaler::Fsr3 || (m_upscaler == Upscaler::Auto && autoMayBeTemporal())) && !m_fsr3Failed && Fsr3Upscaler::exists();
}

glm::vec2 VulkanRenderer::fsr2Jitter(uint32_t frame) const { return Fsr2Pass::jitter(frame, renderExtent(), displayExtent()); }

std::optional<VkRect2D> VulkanRenderer::displayRectVk() const {
    if (!m_displayRectWanted || headsetOutput() || m_frameGenWanted || canvasActive()) return std::nullopt;
    const VkExtent2D full = m_swapChain->extent();
    VkRect2D r{ { m_displayRectWanted->x, m_displayRectWanted->y }, { m_displayRectWanted->width, m_displayRectWanted->height } };
    r.offset.x = std::clamp(r.offset.x, 0, static_cast<int32_t>(full.width) - 1);
    r.offset.y = std::clamp(r.offset.y, 0, static_cast<int32_t>(full.height) - 1);
    r.extent.width = std::clamp(r.extent.width, 16u, full.width - static_cast<uint32_t>(r.offset.x));
    r.extent.height = std::clamp(r.extent.height, 16u, full.height - static_cast<uint32_t>(r.offset.y));
    if (r.extent.width == full.width && r.extent.height == full.height) return std::nullopt;
    return r;
}

// Where the tone map and the overlay draw this frame: the present rect when the game's area moved after the scene was set
// up (setPresentRect, G784), else the display rect.
std::optional<VkRect2D> VulkanRenderer::presentRectVk() const {
    if (canvasActive()) return std::nullopt; // the windows' canvas: no editor's game area
    if (!m_presentRectSet || headsetOutput() || m_frameGenWanted) return displayRectVk();
    if (!m_presentRectWanted) return std::nullopt;
    const VkExtent2D full = m_swapChain->extent();
    VkRect2D r{ { m_presentRectWanted->x, m_presentRectWanted->y }, { m_presentRectWanted->width, m_presentRectWanted->height } };
    r.offset.x = std::clamp(r.offset.x, 0, static_cast<int32_t>(full.width) - 1);
    r.offset.y = std::clamp(r.offset.y, 0, static_cast<int32_t>(full.height) - 1);
    r.extent.width = std::clamp(r.extent.width, 16u, full.width - static_cast<uint32_t>(r.offset.x));
    r.extent.height = std::clamp(r.extent.height, 16u, full.height - static_cast<uint32_t>(r.offset.y));
    if (r.extent.width == full.width && r.extent.height == full.height) return std::nullopt;
    return r;
}

std::optional<PixelRect> VulkanRenderer::displayRect() const {
    const auto r = displayRectVk();
    if (!r) return std::nullopt;
    return PixelRect{ r->offset.x, r->offset.y, r->extent.width, r->extent.height };
}

VkExtent2D VulkanRenderer::displayExtent() const {
    if (canvasActive()) { // G640: every window's picture side by side
        const Canvas c = canvas();
        if (c.layout.size.width > 0 && c.layout.size.height > 0) return { c.layout.size.width, c.layout.size.height };
    }
    if (const auto r = displayRectVk()) return r->extent;
    return m_swapChain->extent();
}

// The tone map and what is drawn over the scene: the display rect, or the whole window.
static void setDisplayViewport(VkCommandBuffer cmd, const std::optional<VkRect2D>& rect, VkExtent2D full) {
    if (!rect) {
        VkViewport viewport{ 0.0f, 0.0f, static_cast<float>(full.width), static_cast<float>(full.height), 0.0f, 1.0f };
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        VkRect2D scissor{ { 0, 0 }, full };
        vkCmdSetScissor(cmd, 0, 1, &scissor);
        return;
    }
    VkViewport viewport{ static_cast<float>(rect->offset.x), static_cast<float>(rect->offset.y), static_cast<float>(rect->extent.width),
                         static_cast<float>(rect->extent.height), 0.0f, 1.0f };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &*rect);
}

float VulkanRenderer::effectiveScale() const {
    if (headsetOutput()) return std::clamp(m_renderScale, 0.4f, 1.0f);
    const VkExtent2D e = displayExtent();
    return scaleForPixelBudget(m_renderScale, m_pixelBudgetMpx, static_cast<float>(e.width), static_cast<float>(e.height));
}

VkExtent2D VulkanRenderer::renderExtent() const {
    VkExtent2D e = headsetOutput() ? m_headsetExtent : displayExtent();
    const float scale = effectiveScale();
    if (scale >= 1.0f) return e;
    return { std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(e.width) * scale))),
             std::max(1u, static_cast<uint32_t>(std::lround(static_cast<float>(e.height) * scale))) };
}

void VulkanRenderer::setMsaaSamples(uint32_t samples) {
    uint32_t want = 1;
    while (want * 2 <= samples && want < 8) want *= 2; // 1, 2, 4 or 8
    const uint32_t maxSupported = static_cast<uint32_t>(m_device->maxUsableSampleCount());
    m_msaa = std::min(want, maxSupported);
    createScenePass(); // renderPass() hands it out from now on
}

// The scene pass's layout: HDR colour (kSceneColorFormat) and the
// swapchain's depth format; the colour ends in colorFinalLayout. With MSAA: the colour
// and depth are multisampled and a third, single-sample attachment
// receives the resolved colour; the render pass does the resolve.
VkRenderPass VulkanRenderer::createSceneCompatiblePass(VkImageLayout colorFinalLayout, PassKind kind) {
    const VkFormat color = kSceneColorFormat, depth = m_swapChain->depthFormat();
    const VkSampleCountFlagBits samples = static_cast<VkSampleCountFlagBits>(m_msaa);
    const bool msaa = m_msaa > 1;

    std::array<VkAttachmentDescription, 3> a{};
    a[0].format = color;
    a[0].samples = samples;
    a[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    // The multisampled colour only lives until it's resolved.
    a[0].storeOp = msaa ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE;
    a[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    a[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    a[0].finalLayout = msaa ? VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL : colorFinalLayout;
    // A split pass keeps the multisampled colour for the pass that resumes it.
    if (kind == PassKind::Split) a[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    a[1].format = depth;
    a[1].samples = samples;
    a[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    // Kept only when a pass after this one reads it (setSceneDepthReadable).
    a[1].storeOp = m_depthReadable ? VK_ATTACHMENT_STORE_OP_STORE : VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a[1].stencilLoadOp = m_swapChain->hasStencil() ? VK_ATTACHMENT_LOAD_OP_CLEAR : VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    a[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    a[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    // G396 (phone 521b9f99a, KHY_SHADOW_SPLIT=1 + KHY_SCENE_SPLIT_PASSES=1: a navy screen): the scene pass is paused and
    // resumed round every module's zone, but a Resume pass dropped its depth at its end when nothing reads it (the phone):
    // the next resume loaded garbage depth and every draw after the first zone failed its depth test. ResumeKeep stores.
    if (kind == PassKind::ResumeKeep) a[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    if (kind == PassKind::Split || kind == PassKind::ResumeKeep) {
        a[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        if (m_swapChain->hasStencil()) a[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
    }
    if (kind == PassKind::Resume || kind == PassKind::ResumeKeep) {
        // Goes on over what the split pass drew (resumeScenePass() makes them attachments again).
        a[0].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        a[0].initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        a[1].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        if (m_swapChain->hasStencil()) a[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        a[1].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    }
    a[2].format = color;
    a[2].samples = VK_SAMPLE_COUNT_1_BIT;
    a[2].loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; // fully written by the resolve
    a[2].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    a[2].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    a[2].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    a[2].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    a[2].finalLayout = colorFinalLayout;

    VkAttachmentReference colorRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkAttachmentReference depthRef{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
    VkAttachmentReference resolveRef{ 2, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colorRef;
    subpass.pResolveAttachments = msaa ? &resolveRef : nullptr;
    subpass.pDepthStencilAttachment = &depthRef;

    // Before the pass clears its images: the last frame that used them has
    // finished writing them (colour, the MSAA colour, depth) and the
    // tone-map pass has finished reading the colour. The scene pass no
    // longer shares pipelines with the swapchain's pass (other formats),
    // so its dependency need not match that one. The hand-off to the
    // tone-map pass is a barrier in beginOverlayPass().
    VkSubpassDependency dependency{};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                              VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT |
                              VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT; // compute reading last frame's images (endScenePass)
    dependency.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

    if (m_device->shadingRateImage()) {
        // Variable-rate shading (ENG-F06): the same pass, plus a shading-rate image as the last attachment
        // (render pass 2 is the only way to give one). Every pass made here has it, so pipelines and
        // framebuffers stay compatible; offscreen ones attach flatShadingRateView().
        const uint32_t n = msaa ? 3u : 2u;
        std::array<VkAttachmentDescription2, 4> a2{};
        for (uint32_t i = 0; i < n; ++i) {
            a2[i].sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
            a2[i].format = a[i].format;
            a2[i].samples = a[i].samples;
            a2[i].loadOp = a[i].loadOp;
            a2[i].storeOp = a[i].storeOp;
            a2[i].stencilLoadOp = a[i].stencilLoadOp;
            a2[i].stencilStoreOp = a[i].stencilStoreOp;
            a2[i].initialLayout = a[i].initialLayout;
            a2[i].finalLayout = a[i].finalLayout;
        }
        VkAttachmentDescription2& rate = a2[n];
        rate.sType = VK_STRUCTURE_TYPE_ATTACHMENT_DESCRIPTION_2;
        rate.format = VK_FORMAT_R8_UINT;
        rate.samples = VK_SAMPLE_COUNT_1_BIT;
        rate.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        rate.storeOp = VK_ATTACHMENT_STORE_OP_STORE; // only read: the flat image is shared and must keep its zeros
        rate.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        rate.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        rate.initialLayout = rate.finalLayout = VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR; // ShadingRatePass leaves it so
        auto ref2 = [](const VkAttachmentReference& r) {
            VkAttachmentReference2 o{};
            o.sType = VK_STRUCTURE_TYPE_ATTACHMENT_REFERENCE_2;
            o.attachment = r.attachment;
            o.layout = r.layout;
            return o;
        };
        const VkAttachmentReference2 color2 = ref2(colorRef), depth2 = ref2(depthRef), resolve2 = ref2(resolveRef);
        const VkAttachmentReference2 rate2 = ref2(VkAttachmentReference{ n, VK_IMAGE_LAYOUT_FRAGMENT_SHADING_RATE_ATTACHMENT_OPTIMAL_KHR });
        VkFragmentShadingRateAttachmentInfoKHR rateInfo{};
        rateInfo.sType = VK_STRUCTURE_TYPE_FRAGMENT_SHADING_RATE_ATTACHMENT_INFO_KHR;
        rateInfo.pFragmentShadingRateAttachment = &rate2;
        rateInfo.shadingRateAttachmentTexelSize = m_device->shadingRateTexel();
        VkSubpassDescription2 sub2{};
        sub2.sType = VK_STRUCTURE_TYPE_SUBPASS_DESCRIPTION_2;
        sub2.pNext = &rateInfo;
        sub2.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub2.colorAttachmentCount = 1;
        sub2.pColorAttachments = &color2;
        sub2.pResolveAttachments = msaa ? &resolve2 : nullptr;
        sub2.pDepthStencilAttachment = &depth2;
        VkSubpassDependency2 dep2{};
        dep2.sType = VK_STRUCTURE_TYPE_SUBPASS_DEPENDENCY_2;
        dep2.srcSubpass = dependency.srcSubpass;
        dep2.dstSubpass = dependency.dstSubpass;
        dep2.srcStageMask = dependency.srcStageMask;
        dep2.dstStageMask = dependency.dstStageMask;
        dep2.srcAccessMask = dependency.srcAccessMask;
        dep2.dstAccessMask = dependency.dstAccessMask;
        VkRenderPassCreateInfo2 info2{};
        info2.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO_2;
        info2.attachmentCount = n + 1;
        info2.pAttachments = a2.data();
        info2.subpassCount = 1;
        info2.pSubpasses = &sub2;
        info2.dependencyCount = 1;
        info2.pDependencies = &dep2;
        VkRenderPass pass = VK_NULL_HANDLE;
        VK_CHECK(vkCreateRenderPass2(m_device->device(), &info2, nullptr, &pass));
        m_device->setRenderPassSamples(pass, samples);
        return pass;
    }

    VkRenderPassCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = msaa ? 3u : 2u;
    info.pAttachments = a.data();
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 1;
    info.pDependencies = &dependency;
    VkRenderPass pass = VK_NULL_HANDLE;
    VK_CHECK(vkCreateRenderPass(m_device->device(), &info, nullptr, &pass));
    m_device->setRenderPassSamples(pass, samples);
    return pass;
}

void VulkanRenderer::createScenePass() {
    VkFormat color = kSceneColorFormat, depth = m_swapChain->depthFormat();
    if (m_scenePass && m_scenePassFormats[0] == color && m_scenePassFormats[1] == depth && m_scenePassSamples == m_msaa &&
        m_scenePassDepthStored == m_depthReadable)
        return;
    // A pass made before may still be in use by a frame in flight (the depth turned readable mid-game: a GPU
    // particle that collides, ENG-F11): wait for them first. Rare: a setting changed.
    if (m_scenePass) waitDeviceIdle(m_device->device());
    if (m_scenePass) vkDestroyRenderPass(m_device->device(), m_scenePass, nullptr);
    if (m_scenePassSplit) vkDestroyRenderPass(m_device->device(), m_scenePassSplit, nullptr);
    if (m_scenePassResume) vkDestroyRenderPass(m_device->device(), m_scenePassResume, nullptr);
    if (m_scenePassResumeKeep) vkDestroyRenderPass(m_device->device(), m_scenePassResumeKeep, nullptr);
    m_scenePassFormats[0] = color;
    m_scenePassFormats[1] = depth;
    m_scenePassSamples = m_msaa;
    m_scenePassDepthStored = m_depthReadable;
    // The pass leaves the 3D image as an attachment; beginOverlayPass()
    // moves it to SHADER_READ_ONLY with a barrier that makes the pass's
    // writes visible to the tone-map pass (a final-layout transition here
    // isn't ordered before it, which tiled GPUs show as unwritten patches).
    m_scenePass = createSceneCompatiblePass(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    m_scenePassSplit = createSceneCompatiblePass(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, PassKind::Split);
    m_scenePassResume = createSceneCompatiblePass(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, PassKind::Resume);
    m_scenePassResumeKeep = createSceneCompatiblePass(VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, PassKind::ResumeKeep);
    // Formats changed: every target was made for the old pass.
    for (uint32_t i = 0; i < kMaxFramesInFlight; ++i) m_sceneTargets[i].extent = {};
}

void VulkanRenderer::destroySceneTarget(uint32_t frame, bool later) {
    if (m_lastDepthFrame == static_cast<int>(frame)) m_lastDepthFrame = -1; // its depth goes with it
    if (m_lastColorFrame == static_cast<int>(frame)) m_lastColorFrame = -1;
    SceneTarget& t = m_sceneTargets[frame];
    VkDevice dev = m_device->device();
    VmaAllocator allocator = m_device->allocator();
    auto destroy = [dev, allocator, old = t] {
        if (old.framebuffer) vkDestroyFramebuffer(dev, old.framebuffer, nullptr);
        if (old.colorView) vkDestroyImageView(dev, old.colorView, nullptr);
        if (old.depthView) vkDestroyImageView(dev, old.depthView, nullptr);
        if (old.msaaColorView) vkDestroyImageView(dev, old.msaaColorView, nullptr);
        if (old.depthSampleView) vkDestroyImageView(dev, old.depthSampleView, nullptr);
        if (old.color) vmaDestroyImage(allocator, old.color, old.colorAlloc);
        if (old.msaaColor) vmaDestroyImage(allocator, old.msaaColor, old.msaaColorAlloc);
        if (old.depth) vmaDestroyImage(allocator, old.depth, old.depthAlloc);
    };
    // A resize hands the old target to the device's deferred list: the other frame slot's command buffer may still read it.
    if (later) m_device->deferDestroy(destroy);
    else destroy();
    t = SceneTarget{};
}

// Only this frame slot's target is touched, and beginFrame() already
// waited on its fence, so this slot's own frame is finished. The other slot's frame may not be: it read this
// slot's picture as "last frame" (shading rate, upscaler history) through descriptor sets that still name its views.
// So a target that changes size is kept alive on the device's deferred list for a few frames instead of being
// destroyed at once (G51: the editor's layout reset resizes the viewport in the first frames; the validation layer
// named the view, the descriptor set and the other slot's command buffer). Task 123: that no longer stops the GPU.
void VulkanRenderer::ensureSceneTarget(uint32_t frame) {
    createScenePass();
    VkExtent2D e = renderExtent();
    SceneTarget& t = m_sceneTargets[frame];
    if (t.framebuffer && t.extent.width == e.width && t.extent.height == e.height && (t.depthSampleView != VK_NULL_HANDLE) == m_depthReadable)
        return;
    destroySceneTarget(frame, true);
    t.extent = e;

    auto makeImage = [&](VkFormat format, VkImageUsageFlags usage, VkImageAspectFlags aspect, VkSampleCountFlagBits samples,
                         VkImage& image, VmaAllocation& alloc, VkImageView& view) {
        VkImageCreateInfo ii{};
        ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.extent = { e.width, e.height, 1 };
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.format = format;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ii.usage = usage;
        ii.samples = samples;
        ii.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VK_CHECK(vmaCreateImage(m_device->allocator(), &ii, &ai, &image, &alloc, nullptr));
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = format;
        vi.subresourceRange = { aspect, 0, 1, 0, 1 };
        VK_CHECK(vkCreateImageView(m_device->device(), &vi, nullptr, &view));
    };
    const VkSampleCountFlagBits samples = static_cast<VkSampleCountFlagBits>(m_msaa);
    // Storage too: the path-traced reference view (task 68b, PathTracePass) writes its picture into it before
    // the tone map (RGBA16F supports storage on every Vulkan device).
    makeImage(m_scenePassFormats[0], VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
              VK_IMAGE_ASPECT_COLOR_BIT, VK_SAMPLE_COUNT_1_BIT, t.color, t.colorAlloc, t.colorView);
    makeImage(m_scenePassFormats[1], VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | (m_depthReadable ? VK_IMAGE_USAGE_SAMPLED_BIT : 0),
              VK_IMAGE_ASPECT_DEPTH_BIT | (m_swapChain->hasStencil() ? VK_IMAGE_ASPECT_STENCIL_BIT : 0), samples, t.depth,
              t.depthAlloc, t.depthView);
    if (m_depthReadable) {
        // Shaders read depth only: a view of that aspect alone.
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = t.depth;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = m_scenePassFormats[1];
        vi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
        VK_CHECK(vkCreateImageView(m_device->device(), &vi, nullptr, &t.depthSampleView));
    }
    std::vector<VkImageView> views;
    if (m_msaa > 1) {
        makeImage(m_scenePassFormats[0], VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, VK_IMAGE_ASPECT_COLOR_BIT, samples, t.msaaColor,
                  t.msaaColorAlloc, t.msaaColorView);
        views = { t.msaaColorView, t.depthView, t.colorView }; // attachment 2 = resolve target
    } else {
        views = { t.colorView, t.depthView };
    }
    if (m_device->shadingRateImage()) views.push_back(shadingRatePass().view(frame, e)); // the last attachment (ENG-F06)
    VkFramebufferCreateInfo fb{};
    fb.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fb.renderPass = m_scenePass;
    fb.attachmentCount = static_cast<uint32_t>(views.size());
    fb.pAttachments = views.data();
    fb.width = e.width;
    fb.height = e.height;
    fb.layers = 1;
    VK_CHECK(vkCreateFramebuffer(m_device->device(), &fb, nullptr, &t.framebuffer));
}

static void setFullViewport(VkCommandBuffer cmd, VkExtent2D e) {
    VkViewport viewport{ 0.0f, 0.0f, static_cast<float>(e.width), static_cast<float>(e.height), 0.0f, 1.0f };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    VkRect2D scissor{ { 0, 0 }, e };
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}

void VulkanRenderer::beginView(const VkRect2D& rect, bool clear) {
    VkCommandBuffer cmd = m_commandBuffers[m_currentFrame];
    if (m_viewRectCount < m_viewRects.size()) m_viewRects[m_viewRectCount++] = rect; // next frame's foveated centres (ENG-F06)
    VkViewport viewport{ static_cast<float>(rect.offset.x), static_cast<float>(rect.offset.y), static_cast<float>(rect.extent.width),
                         static_cast<float>(rect.extent.height), 0.0f, 1.0f };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &rect);
    if (!clear || rect.extent.width == 0 || rect.extent.height == 0) return;
    VkClearAttachment att[2]{};
    att[0].aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    att[0].colorAttachment = 0;
    const glm::vec3 background = m_seeThrough ? glm::vec3(0.0f) : m_clearScene;
    att[0].clearValue.color = { { background.r, background.g, background.b, 1.0f } };
    att[1].aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
    att[1].clearValue.depthStencil = { 1.0f, 0 };
    VkClearRect cr{ rect, 0, 1 };
    vkCmdClearAttachments(cmd, 2, att, 1, &cr);
}

ShadingRatePass& VulkanRenderer::shadingRatePass() {
    if (!m_shadingRatePass) m_shadingRatePass = std::make_unique<ShadingRatePass>(*m_device);
    return *m_shadingRatePass;
}

VkImageView VulkanRenderer::flatShadingRateView() { return m_device->shadingRateImage() ? shadingRatePass().flatView() : VK_NULL_HANDLE; }

// Fills this frame slot's shading-rate image before the 3D pass reads it
// (ENG-F06): last frame's views and finished colour, this frame's settings.
void VulkanRenderer::recordShadingRate(VkCommandBuffer cmd) {
    ShadingRatePass& pass = shadingRatePass();
    // KHY_VRS_STATS=1: the shares in the log every 60 frames, for demos with no Lua and no panel (BUILD's silk stills, 2026-12-02).
    static const bool logStats = [] { const char* e = std::getenv("KHY_VRS_STATS"); return e && e[0] == '1'; }();
    const bool keepStats = m_shadingRateKeepStats || m_shadingRatePanelStats || m_shadingRateTiles || logStats;
    if (keepStats) {
        // This slot's rates from two frames ago (its fence was waited for in beginFrame).
        const ShadingRatePass::Stats& st = pass.stats(m_currentFrame);
        m_shadingRateStats.valid = st.valid;
        if (st.valid) {
            m_shadingRateStats.shaded = st.shaded;
            m_shadingRateStats.full = st.full;
            m_shadingRateStats.half = st.half;
            m_shadingRateStats.quarter = st.quarter;
            m_shadingRateStats.tiles = { st.tiles.width, st.tiles.height };
            { const VkExtent2D t = m_device->shadingRateTexel(); m_shadingRateStats.texel = { t.width, t.height }; }
            m_shadingRateStats.rates = st.rates;
            static uint64_t logged = 0;
            if (logStats && ++logged % 60 == 0)
                log::get("VRS")->info("shading rate stats: shaded {:.3f} full {:.3f} half {:.3f} quarter {:.3f} ({} x {} tiles)", st.shaded, st.full, st.half,
                                      st.quarter, st.tiles.width, st.tiles.height);
        }
    } else {
        m_shadingRateStats.valid = false;
    }
    ShadingRatePass::Frame f;
    f.params = shadingRate();
    f.render = renderExtent();
    if (m_lastColorFrame >= 0 && static_cast<uint32_t>(m_lastColorFrame) != m_currentFrame) {
        const SceneTarget& last = m_sceneTargets[m_lastColorFrame];
        f.lastFrame = last.colorView;
        f.lastFrameExtent = last.extent;
    }
    f.views = m_lastViewRects;
    f.viewCount = m_lastViewRectCount;
    f.exposure = m_post.tone.y;
    f.stats = keepStats;
    static const uint32_t zoneId = Profiler::get().intern("gpu: shading rate");
    const GpuZone zone(*this, zoneId);
    pass.record(cmd, m_currentFrame, f);
}

void VulkanRenderer::beginRenderPass(bool split) {
    VkCommandBuffer cmd = m_commandBuffers[m_currentFrame];

    std::array<VkClearValue, 3> clearValues{}; // [2]: MSAA resolve target, not cleared
    const glm::vec3 background = m_seeThrough ? glm::vec3(0.0f) : m_clearScene;
    clearValues[0].color = { { background.r, background.g, background.b, 1.0f } };
    clearValues[1].depthStencil = { 1.0f, 0 };

    ensureSceneTarget(m_currentFrame);
    if (m_device->shadingRateImage()) recordShadingRate(cmd);
    VkRenderPassBeginInfo renderPassInfo{};
    renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    renderPassInfo.renderPass = split ? m_scenePassSplit : m_scenePass;
    renderPassInfo.framebuffer = m_sceneTargets[m_currentFrame].framebuffer;
    VkExtent2D extent = renderExtent();
    renderPassInfo.renderArea.offset = { 0, 0 };
    renderPassInfo.renderArea.extent = extent;
    renderPassInfo.clearValueCount = m_msaa > 1 ? 3u : 2u;
    renderPassInfo.pClearValues = clearValues.data();

    vkCmdBeginRenderPass(cmd, &renderPassInfo, VK_SUBPASS_CONTENTS_INLINE);
    m_inScenePass = true;
    m_overlayOpen = false;
    setFullViewport(cmd, extent);
}


VulkanRenderer::SceneImages VulkanRenderer::sceneImages() const {
    const SceneTarget& t = m_sceneTargets[m_currentFrame];
    return SceneImages{ t.colorView, t.depthSampleView, t.extent, m_scenePassSamples, t.color };
}

Renderer::SceneDepth VulkanRenderer::lastFrameDepth() const {
    if (m_lastDepthFrame < 0 || static_cast<uint32_t>(m_lastDepthFrame) == m_currentFrame) return {};
    const SceneTarget& t = m_sceneTargets[m_lastDepthFrame];
    if (!t.depthSampleView) return {};
    SceneDepth d;
    d.texture.view = rhi::VulkanCommandList::toHandle(t.depthSampleView);
    d.texture.depth = true;
    d.size = { t.extent.width, t.extent.height };
    d.samples = m_lastDepthSamples;
    d.viewProj = m_motionBlurPrevViewProj;
    return d;
}

const DepthMap* VulkanRenderer::occlusionMap() {
    if (!m_occlusionOn || !m_occlusionSingleView || !m_depthMap) return nullptr;
    if (!m_occlusionReadThisFrame) {
        m_occlusionRead = m_depthMap->read(m_currentFrame);
        m_occlusionReadThisFrame = true;
    }
    return m_occlusionRead;
}

void VulkanRenderer::endScenePass() {
    if (!m_inScenePass) return;
    m_inScenePass = false;
    m_lastColorFrame = static_cast<int>(m_currentFrame); // read by the next frame's adaptive shading rate (ENG-F06)
    VkCommandBuffer cmd = m_commandBuffers[m_currentFrame];
    vkCmdEndRenderPass(cmd);

    // The 3D image: attachment -> sampled, its writes (and the MSAA
    // resolve) finished and visible before the tone-map pass (and any
    // compute between) reads it. The depth too, when it is kept.
    const SceneTarget& t = m_sceneTargets[m_currentFrame];
    std::array<VkImageMemoryBarrier, 2> b{};
    b[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b[0].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    b[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    b[0].oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    b[0].newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b[0].image = t.color;
    b[0].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    b[1] = b[0];
    b[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    b[1].oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    b[1].newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    b[1].image = t.depth;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    if (m_swapChain->hasStencil()) aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    b[1].subresourceRange = { aspect, 0, 1, 0, 1 };
    const bool depth = t.depthSampleView != VK_NULL_HANDLE;
    VkPipelineStageFlags src = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    if (depth) src |= VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
    vkCmdPipelineBarrier(cmd, src, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                         depth ? 2u : 1u, b.data());
}

void VulkanRenderer::pauseScenePass() { endScenePass(); }

void VulkanRenderer::resumeScenePass(bool again) {
    if (m_inScenePass) return;
    VkCommandBuffer cmd = m_commandBuffers[m_currentFrame];
    // Back to attachments, after whatever read them while paused (a fragment
    // or compute shader) is done; the multisampled colour never left.
    const SceneTarget& t = m_sceneTargets[m_currentFrame];
    std::array<VkImageMemoryBarrier, 2> b{};
    b[0].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b[0].srcAccessMask = 0;
    b[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    b[0].oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    b[0].newLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
    b[0].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b[0].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b[0].image = t.color;
    b[0].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    b[1] = b[0];
    b[1].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
    b[1].oldLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
    b[1].newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
    b[1].image = t.depth;
    VkImageAspectFlags aspect = VK_IMAGE_ASPECT_DEPTH_BIT;
    if (m_swapChain->hasStencil()) aspect |= VK_IMAGE_ASPECT_STENCIL_BIT;
    b[1].subresourceRange = { aspect, 0, 1, 0, 1 };
    const bool depth = t.depthSampleView != VK_NULL_HANDLE; // only a readable depth left its attachment layout
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                             VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,
                         0, 0, nullptr, 0, nullptr, depth ? 2u : 1u, b.data());
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = again ? m_scenePassResumeKeep : m_scenePassResume;
    info.framebuffer = t.framebuffer;
    info.renderArea.offset = { 0, 0 };
    info.renderArea.extent = renderExtent();
    vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
    m_inScenePass = true;
    setFullViewport(cmd, renderExtent());
}

void VulkanRenderer::setColorLut(std::shared_ptr<const ColorLut> lut) {
    if (lut == m_lut) return;
    // A frame in flight may still read the old table: it goes to the device's deferred list, not under a wait (task 123).
    if (m_lutTexture) {
        std::shared_ptr<ColorLutTexture> old = std::move(m_lutTexture);
        m_device->deferDestroy([old] {});
    }
    m_lut = std::move(lut);
    m_lutTexture = m_lut && m_lut->size >= 2 ? std::make_unique<ColorLutTexture>(*m_device, *m_lut) : nullptr;
}

namespace {
// A GPU zone round a part of the post chain (the phone's "post and overlay" took 12.4 ms: which part?). Named "gpu: <name>".
struct PostZone {
    VulkanRenderer& r;
    int zone;
    PostZone(VulkanRenderer& renderer, const char* name) : r(renderer), zone(-1) {
        static std::unordered_map<const char*, uint32_t> ids; // names are string literals: one id each
        auto [it, added] = ids.try_emplace(name, 0u);
        if (added) it->second = Profiler::get().intern(std::string("gpu: ") + name);
        zone = r.beginGpuZone(it->second);
    }
    ~PostZone() { r.endGpuZone(zone); }
};
} // namespace

void VulkanRenderer::beginOverlayPass() {
    if (!m_inScenePass && m_overlayOpen) {
        // Same pass continues: only undo a split-screen view's viewport.
        // The overlay is window-sized (headset or not), or the display rect.
        setDisplayViewport(m_commandBuffers[m_currentFrame], presentRectVk(), m_swapChain->extent());
        return;
    }
    endScenePass();
    m_overlayOpen = true;
    VkCommandBuffer cmd = m_commandBuffers[m_currentFrame];
    const SceneTarget& t = m_sceneTargets[m_currentFrame];
    m_postSource = t.colorView;
    m_postSourceLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkExtent2D postExtent = t.extent;
    // FSR 3.1 or 2 (ENG-F14): the scene up to display size, temporally, before anything else reads it.
    m_fsr2Ran = m_fsr3Ran = false;
    std::optional<PostZone> postZone;
    postZone.emplace(*this, "post: upscaler");
    if (fsr2Wanted() && m_fsr2CameraSet && t.depthSampleView != VK_NULL_HANDLE && m_scenePassSamples <= 1) {
        if (!m_fsr2) m_fsr2 = std::make_unique<Fsr2Pass>(*m_device);
        Fsr2Pass::Frame f;
        f.color = t.color;
        f.colorView = t.colorView;
        f.depth = t.depth;
        f.depthView = t.depthSampleView;
        f.depthFormat = m_swapChain->depthFormat();
        f.depthHasStencil = m_swapChain->hasStencil();
        f.render = t.extent;
        f.display = displayExtent();
        f.jitteredViewProj = m_fsr2Camera.jitteredViewProj;
        f.viewProj = m_fsr2Camera.viewProj;
        f.previousViewProj = m_fsr2HavePrev ? m_fsr2PrevViewProj : m_fsr2Camera.viewProj;
        f.jitterPixels = m_fsr2Camera.jitterPixels;
        f.nearPlane = m_fsr2Camera.nearPlane;
        f.farPlane = m_fsr2Camera.farPlane;
        f.fovYRadians = m_fsr2Camera.fovYRadians;
        f.frameMs = m_fsr2Camera.frameMs;
        f.sharpness = std::clamp(1.0f - m_upscaleSharpness * 0.5f, 0.0f, 1.0f); // stops (0 most) -> FSR 2's 0..1 (1 most)
        f.reset = !m_fsr2HavePrev;
        f.fsr3 = useFsr3();
        f.depthFullView = t.depthView;
        if (m_extraObjectMotion.empty()) {
            f.objects = m_objectMotion;
        } else {
            f.objects = [this](const ObjectMotionPass& pass) {
                if (m_objectMotion) m_objectMotion(pass);
                for (const auto& w : m_extraObjectMotion) w.second(pass);
            };
        }
        if (m_fsr2->record(cmd, m_currentFrame, f)) {
            m_postSource = m_fsr2->output();
            m_postSourceLayout = VK_IMAGE_LAYOUT_GENERAL;
            postExtent = f.display;
            m_fsr2Ran = true;
            m_fsr3Ran = f.fsr3;
        } else if (f.fsr3) {
            m_fsr3Failed = true; // FSR 2 from the next frame
        } else {
            m_fsr2Failed = true; // FSR 1 from now on
        }
        m_fsr2PrevViewProj = m_fsr2Camera.viewProj;
    }
    m_fsr2HavePrev = m_fsr2Ran;
    m_fsr2CameraSet = false;
    m_upscaledWith = m_fsr3Ran ? Upscaler::Fsr3 : m_fsr2Ran ? Upscaler::Fsr2 : !scaled() ? Upscaler::Bilinear : m_upscaler == Upscaler::Bilinear ? Upscaler::Bilinear : Upscaler::Fsr1;
    postZone.reset();
    postZone.emplace(*this, "post: anti-aliasing");
    if (m_smaaOn && !m_fsr2Ran) {
        // Anti-aliasing over the finished scene, before the tone map reads it (outside any pass).
        if (!m_smaa) m_smaa = std::make_unique<SmaaPass>(*m_device);
        m_smaa->record(cmd, m_currentFrame, t.colorView, t.extent);
        m_postSource = m_smaa->output();
        m_postSourceLayout = VK_IMAGE_LAYOUT_GENERAL;
    } else if ((m_fxaaOn || m_cmaaOn) && !m_fsr2Ran) {
        // PF10: the cheap options beside SMAA, over the same image (CMAA wins over FXAA).
        if (m_fxaa && m_fxaa->cmaa() != m_cmaaOn) m_fxaa.reset();
        if (!m_fxaa) m_fxaa = std::make_unique<FxaaPass>(*m_device, m_cmaaOn);
        m_fxaa->record(cmd, m_currentFrame, t.colorView, t.extent);
        m_postSource = m_fxaa->output();
        m_postSourceLayout = VK_IMAGE_LAYOUT_GENERAL;
    }
    const bool taa = m_taaOn && t.depthSampleView != VK_NULL_HANDLE;
    if (taa) {
        // Then the history of earlier frames, reprojected with last frame's camera.
        if (!m_taa) m_taa = std::make_unique<TaaPass>(*m_device);
        m_taa->record(cmd, m_currentFrame, m_postSource, m_postSourceLayout, t.depthSampleView, m_scenePassSamples, t.extent,
                      m_taaPrevViewProj * glm::inverse(m_taaViewProj), m_taaHavePrev);
        m_postSource = m_taa->output();
        m_postSourceLayout = VK_IMAGE_LAYOUT_GENERAL;
        m_taaPrevViewProj = m_taaViewProj;
    }
    m_taaHavePrev = taa;
    postZone.reset();
    postZone.emplace(*this, "post: depth of field and motion blur");
    if (m_dofOn && t.depthSampleView != VK_NULL_HANDLE && !m_fsr2Ran) { // render size only, for now
        // Depth of field over the anti-aliased light, before bloom spreads it.
        if (!m_dof) m_dof = std::make_unique<DofPass>(*m_device);
        m_dof->settings() = m_dofSettings;
        m_dof->record(cmd, m_currentFrame, m_postSource, m_postSourceLayout, t.depthSampleView, m_scenePassSamples, t.extent, m_dofProj, m_dofDt);
        m_postSource = m_dof->output();
        m_postSourceLayout = VK_IMAGE_LAYOUT_GENERAL;
    }
    const bool blur = m_motionBlurOn && t.depthSampleView != VK_NULL_HANDLE && !m_fsr2Ran;
    if (blur) {
        // Motion blur along each pixel's movement since last frame, before bloom spreads the light.
        if (!m_motionBlur) m_motionBlur = std::make_unique<MotionBlurPass>(*m_device);
        m_motionBlur->settings() = m_motionBlurSettings;
        m_motionBlur->record(cmd, m_currentFrame, m_postSource, m_postSourceLayout, t.depthSampleView, m_scenePassSamples, t.extent,
                             m_motionBlurPrevViewProj * glm::inverse(m_taaViewProj), m_dofProj, m_motionBlurHavePrev);
        m_postSource = m_motionBlur->output();
        m_postSourceLayout = VK_IMAGE_LAYOUT_GENERAL;
    }
    m_motionBlurPrevViewProj = m_taaViewProj;
    m_motionBlurHavePrev = blur;
    m_lastDepthFrame = t.depthSampleView ? static_cast<int>(m_currentFrame) : -1;
    if (m_occlusionOn && m_occlusionSingleView && t.depthSampleView) {
        // This frame's depth map for the CPU, two frames from now (occlusionMap()).
        if (!m_depthMap) m_depthMap = std::make_unique<DepthMapPass>(*m_device);
        m_depthMap->record(cmd, m_currentFrame, t.depthSampleView, m_scenePassSamples, t.extent, m_taaViewProj);
    } else if (m_depthMap) {
        m_depthMap->forget(); // off or split: an old map would hide things wrongly when it comes back
    }
    m_lastDepthSamples = m_scenePassSamples;
    postZone.reset();
    postZone.emplace(*this, "post: bloom");
    m_bloomSource = VK_NULL_HANDLE;
    if (m_bloomOn) {
        // Bloom over the anti-aliased light, mixed in by the tone map.
        if (!m_bloom) m_bloom = std::make_unique<BloomPass>(*m_device);
        m_bloom->record(cmd, m_currentFrame, m_postSource, m_postSourceLayout, postExtent);
        m_bloomSource = m_bloom->output();
    }
    postZone.reset();

    // Frame generation (setFrameGeneration): only over FSR 3.1's images, not with a headset,
    // and with a spare swapchain image for the generated picture.
    m_frameGenActive = m_frameGenWanted && m_fsr3Ran && !headsetOutput() && !canvasActive() && Fsr3FrameGen::exists() && m_swapChain->imageCount() >= 3;
    if (m_frameGenWanted && !m_frameGenActive && !m_frameGenLogged) {
        m_frameGenLogged = true;
        log::get("FSR3")->info("frame generation waits for FSR 3.1 upscaling (render scale below 1, no MSAA), no headset and 3+ swapchain images");
    }
    if (!m_frameGenActive) m_frameGenWasActive = false;
    if (headsetOutput() || m_frameGenActive) {
        beginHeadsetOverlay(cmd);
        return;
    }
    // The swapchain's own pass: it clears the image (the acquire semaphore
    // is waited on at COLOR_ATTACHMENT_OUTPUT, which its dependency chains
    // after), and the tone map covers every pixel before the UI draws.
    std::array<VkClearValue, 2> clearValues{};
    clearValues[1].depthStencil = { 1.0f, 0 };
    const VkExtent2D full = m_swapChain->extent();
    VkRenderPassBeginInfo info{};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    info.renderPass = m_swapChain->renderPass();
    info.framebuffer = m_swapChain->framebuffer(m_currentImageIndex);
    info.renderArea = { { 0, 0 }, full };
    info.clearValueCount = static_cast<uint32_t>(clearValues.size());
    info.pClearValues = clearValues.data();
    vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
    // The picture goes into the display rect (the editor's scene view) or
    // the whole window; the rest stays cleared for the panels over it.
    if (canvasActive()) {
        // G640: the picture holds every window; this window's part is at the canvas's left (windowCanvas). The tone
        // map's triangle covers the whole canvas and the scissor keeps this window's part; the UI then gets the window.
        const Canvas c = canvas();
        const VkViewport viewport{ 0.0f, 0.0f, static_cast<float>(c.layout.size.width), static_cast<float>(c.layout.size.height), 0.0f, 1.0f };
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        const VkRect2D scissor{ { 0, 0 }, full };
        vkCmdSetScissor(cmd, 0, 1, &scissor);
        drawPostPass(cmd);
        setDisplayViewport(cmd, std::nullopt, full);
        return;
    }
    setDisplayViewport(cmd, presentRectVk(), full);
    drawPostPass(cmd);
}

void VulkanRenderer::createPostPass() {
    VkDevice dev = m_device->device();
    // Linear filtering upscales a scene drawn at a render scale below 1;
    // at scale 1 every pixel samples its own texel centre.
    VkSamplerCreateInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    si.magFilter = VK_FILTER_LINEAR;
    si.minFilter = VK_FILTER_LINEAR;
    si.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    si.maxLod = 0.0f;
    VK_CHECK(vkCreateSampler(dev, &si, nullptr, &m_postSampler));

    // Binding 0: the scene light; 1: bloom; 2: the colour LUT (ENG-F10).
    std::array<VkDescriptorSetLayoutBinding, 3> bindings{};
    for (uint32_t i = 0; i < 3; ++i) bindings[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo li{};
    li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    li.bindingCount = static_cast<uint32_t>(bindings.size());
    li.pBindings = bindings.data();
    VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &m_postSetLayout));

    VkDescriptorPoolSize size{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 * kMaxFramesInFlight };
    m_identityLut = std::make_unique<ColorLutTexture>(*m_device, ColorLut::identity(2));
    VkDescriptorPoolCreateInfo pi{};
    pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pi.maxSets = kMaxFramesInFlight;
    pi.poolSizeCount = 1;
    pi.pPoolSizes = &size;
    VK_CHECK(vkCreateDescriptorPool(dev, &pi, nullptr, &m_postPool));
    std::array<VkDescriptorSetLayout, kMaxFramesInFlight> layouts;
    layouts.fill(m_postSetLayout);
    VkDescriptorSetAllocateInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    ai.descriptorPool = m_postPool;
    ai.descriptorSetCount = kMaxFramesInFlight;
    ai.pSetLayouts = layouts.data();
    VK_CHECK(vkAllocateDescriptorSets(dev, &ai, m_postSets));
}

void VulkanRenderer::destroyPostPass() {
    VkDevice dev = m_device->device();
    m_postPipeline.reset();
    if (m_postPool) vkDestroyDescriptorPool(dev, m_postPool, nullptr);
    if (m_postSetLayout) vkDestroyDescriptorSetLayout(dev, m_postSetLayout, nullptr);
    if (m_postSampler) vkDestroySampler(dev, m_postSampler, nullptr);
    m_postPool = VK_NULL_HANDLE;
    m_postSetLayout = VK_NULL_HANDLE;
    m_postSampler = VK_NULL_HANDLE;
}

namespace {
// engine/shaders/tonemap_post.frag's push constants: the curve and look, then the
// colour-blind correction's rows, then the upscaler (ENG-F14). 128 bytes: all Vulkan promises.
struct PostPush {
    PostParams post;
    glm::vec4 colorRow0, colorRow1, colorRow2;
    glm::vec4 upscale; // x = 1: FSR 1-style, y = sharpness (stops)
};
static_assert(sizeof(PostPush) == 128, "the tone-map pass's push constants");
} // namespace

// One full-screen triangle: this frame's scene image through the tone
// map, exposure and look (engine/shaders/tonemap_post.frag), into the swapchain.
Pipeline& VulkanRenderer::postPipelineFor(VkRenderPass pass, VkFormat format, std::unique_ptr<Pipeline>& slot, VkFormat& slotFormat) {
    if (!slot || slotFormat != format) {
        // The old pipeline may still be used by a frame in flight.
        if (slot) retire(std::move(slot));
        PipelineConfig config;
        config.useVertexInput = false;
        config.cullMode = rhi::CullMode::None;
        config.depthTestEnable = false;
        config.depthWriteEnable = false;
        config.pushConstantRange = { rhi::kFragment, 0, sizeof(PostPush) };
        slot = vk::makePipeline(*m_device, pass, "shaders/rml_fullscreen.vert.spv", "shaders/tonemap_post.frag.spv", config, { &m_postSetLayout, 1 });
        slotFormat = format;
    }
    return *slot;
}

void VulkanRenderer::drawPostPass(VkCommandBuffer cmd) {
    Pipeline& pipeline = postPipelineFor(m_swapChain->renderPass(), m_swapChain->imageFormat(), m_postPipeline, m_postFormat);
    // This slot's previous frame has finished (beginFrame waited on its
    // fence), so its set can point at this frame's scene image.
    const ColorLutTexture& lut = m_lutTexture ? *m_lutTexture : *m_identityLut;
    const std::array<VkDescriptorImageInfo, 3> images{ { { m_postSampler, m_postSource, m_postSourceLayout },
                                                         m_bloomSource ? VkDescriptorImageInfo{ m_postSampler, m_bloomSource, VK_IMAGE_LAYOUT_GENERAL }
                                                                       : VkDescriptorImageInfo{ m_postSampler, m_postSource, m_postSourceLayout },
                                                         { lut.sampler(), lut.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL } } };
    std::array<VkWriteDescriptorSet, 3> w{};
    for (uint32_t i = 0; i < 3; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = m_postSets[m_currentFrame];
        w[i].dstBinding = i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        w[i].pImageInfo = &images[i];
    }
    vkUpdateDescriptorSets(m_device->device(), static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);
    drawPostTriangle(cmd, pipeline, m_swapChain->encodesSrgb());
}

// The set is this frame's (drawPostPass wrote it before the main window's pass used it; it is not written again
// while bound): the extra windows' passes draw the same picture with it (G640).
void VulkanRenderer::drawPostTriangle(VkCommandBuffer cmd, Pipeline& pipeline, bool encodesSrgb) {
    vk::bind(cmd, pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, vk::layout(pipeline), 0, 1, &m_postSets[m_currentFrame], 0, nullptr);
    PostParams post = m_post;
    post.tone.w = m_bloomSource && m_bloom ? m_bloom->settings().strength : 0.0f;
    post.lookPower.a = m_lutTexture ? static_cast<float>(m_lutTexture->size()) : 0.0f;
    post.tone.z = encodesSrgb ? 0.0f : 1.0f; // a UNORM (10-bit) swapchain: the shader encodes sRGB
    const bool fsr = m_upscaler != Upscaler::Bilinear && scaled() && !m_fsr2Ran; // FSR 2 already brought it up
    PostPush push{ post, m_colorRows[0], m_colorRows[1], m_colorRows[2], glm::vec4(fsr ? 1.0f : 0.0f, m_upscaleSharpness, m_seeThrough ? 1.0f : 0.0f, 0.0f) };
    vkCmdPushConstants(cmd, vk::layout(pipeline), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(PostPush), &push);
    vkCmdDraw(cmd, 3, 1, 0, 0);
}

void VulkanRenderer::endFrame() {
    VkCommandBuffer cmd = m_commandBuffers[m_currentFrame];
    // This frame's views give the next frame's foveated centres (ENG-F06).
    m_lastViewRects = m_viewRects;
    m_lastViewRectCount = m_viewRectCount;
    m_viewRectCount = 0;
    // A frame with nothing drawn over the 3D image still needs it tone mapped.
    beginOverlayPass();
    vkCmdEndRenderPass(cmd);
    if (headsetOutput()) {
        if (m_frameTap) {
            TapImages images;
            images.image = m_eyeTargets[m_currentFrame].color;
            images.format = m_eyeTargets[m_currentFrame].format;
            images.extent = m_eyeTargets[m_currentFrame].extent;
            images.overlay = m_overlayTargets[m_currentFrame].color;
            images.overlayExtent = m_overlayTargets[m_currentFrame].extent;
            m_frameTap(cmd, images);
        }
        drawHeadsetMirror(cmd); // the window: the eyes with the overlay over them
    } else if (m_frameGenActive) {
        recordFrameGeneration(cmd); // the generated picture and this frame's, each with the overlay
        if (m_frameTap && m_swapChain->readable()) {
            TapImages images;
            images.image = m_swapChain->image(m_currentImageIndex);
            images.format = m_swapChain->imageFormat();
            images.extent = m_swapChain->extent();
            m_frameTap(cmd, images);
        }
    } else if (m_frameTap && m_swapChain->readable()) {
        TapImages images;
        images.image = m_swapChain->image(m_currentImageIndex);
        images.format = m_swapChain->imageFormat();
        images.extent = m_swapChain->extent();
        m_frameTap(cmd, images);
    }
    drawWindowOutputs(cmd); // G640: each extra window's part of the picture, in its own pass
    if (!m_captureRequests.empty()) recordCapture(cmd);
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, m_timestampPools[m_currentFrame], 1);
    VK_CHECK(vkEndCommandBuffer(cmd));
    m_recording = false;
    m_submitUs[m_currentFrame] = Profiler::get().nowUs();

    // With a generated picture (frame generation) the frame holds two swapchain images.
    const bool two = m_frameGenActive && m_genAcquired;
    VkSemaphore signalSemaphores[] = { renderFinished(m_currentImageIndex) };
    // The main window's image (and the generated picture's), then each extra window's that this frame holds (G640).
    std::vector<VkSemaphore> waits{ m_imageAvailable[m_currentFrame] };
    std::vector<VkSemaphore> bothSignals{ signalSemaphores[0] };
    if (two) {
        waits.push_back(m_genAvailable[m_currentFrame]);
        bothSignals.push_back(renderFinished(m_genImageIndex));
    }
    for (auto& w : m_windowOutputs) {
        if (!w->acquired) continue;
        waits.push_back(w->imageAvailable[static_cast<size_t>(m_currentFrame)]);
        bothSignals.push_back(windowRenderFinished(*w, w->imageIndex));
    }
    const std::vector<VkPipelineStageFlags> waitStages(waits.size(), VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.waitSemaphoreCount = static_cast<uint32_t>(waits.size());
    submitInfo.pWaitSemaphores = waits.data();
    submitInfo.pWaitDstStageMask = waitStages.data();
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    submitInfo.signalSemaphoreCount = static_cast<uint32_t>(bothSignals.size());
    submitInfo.pSignalSemaphores = bothSignals.data();

    VK_CHECK(vkQueueSubmit(m_device->graphicsQueue(), 1, &submitInfo, m_inFlightFences[m_currentFrame]));

    if (two) { // the generated picture first, then this frame's (pacePresent)
        VkPresentInfoKHR gen{};
        gen.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        gen.waitSemaphoreCount = 1;
        gen.pWaitSemaphores = &bothSignals[1];
        VkSwapchainKHR chain = m_swapChain->handle();
        gen.swapchainCount = 1;
        gen.pSwapchains = &chain;
        gen.pImageIndices = &m_genImageIndex;
        const VkResult r = vkQueuePresentKHR(m_device->presentQueue(), &gen);
        if (r != VK_SUCCESS && r != VK_SUBOPTIMAL_KHR && r != VK_ERROR_OUT_OF_DATE_KHR) throw std::runtime_error("failed to present the generated picture");
        pacePresent();
    }

    VkPresentInfoKHR presentInfo{};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = signalSemaphores;
    VkSwapchainKHR swapChains[] = { m_swapChain->handle() };
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = swapChains;
    presentInfo.pImageIndices = &m_currentImageIndex;

    VkResult result = vkQueuePresentKHR(m_device->presentQueue(), &presentInfo);
    if (result == VK_SUCCESS || result == VK_SUBOPTIMAL_KHR) ++m_mainPresents;
    presentWindowOutputs();

    // While the compositor turns the image, SUBOPTIMAL comes every frame;
    // only a turn of the screen since the swapchain was made needs a new one.
    const bool suboptimal = result == VK_SUBOPTIMAL_KHR && (!m_swapChain->compositorRotates() || m_swapChain->screenTurned());
    if (result == VK_ERROR_OUT_OF_DATE_KHR || suboptimal || m_window.wasResized()) {
        m_window.clearResizedFlag();
        recreateSwapChain();
    } else if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        // SUBOPTIMAL while the compositor rotates (a landscape game on a
        // portrait phone) is expected every frame: the image was shown.
        throw std::runtime_error("failed to present swapchain image");
    }

    m_currentFrame = (m_currentFrame + 1) % kMaxFramesInFlight;
}

// ---- More windows (G640) -------------------------------------------------------------------------------------------

bool VulkanRenderer::canvasActive() const { return !m_windowOutputs.empty() && !headsetOutput(); }

VulkanRenderer::Canvas VulkanRenderer::canvas() const {
    Canvas c;
    std::vector<PixelSize> sizes;
    c.ids.push_back(0);
    const VkExtent2D main = m_swapChain->extent();
    sizes.push_back({ main.width, main.height });
    if (canvasActive()) {
        for (const auto& w : m_windowOutputs) {
            c.ids.push_back(w->id);
            const bool shown = w->swapChain && w->swapChain->handle() != VK_NULL_HANDLE && !m_window.minimizedOf(w->id);
            const VkExtent2D e = shown ? w->swapChain->extent() : VkExtent2D{ 0, 0 };
            sizes.push_back({ e.width, e.height });
        }
    }
    c.layout = windowCanvas(sizes);
    return c;
}

uint64_t VulkanRenderer::windowPresents(int windowId) const {
    if (windowId == 0) return m_mainPresents;
    for (const auto& w : m_windowOutputs)
        if (w->id == windowId) return w->presents;
    return 0;
}

bool VulkanRenderer::addWindowOutput(int windowId) {
    auto out = log::get("Renderer");
    if (windowId <= 0) return false;
    for (const auto& w : m_windowOutputs)
        if (w->id == windowId) return true;
    if (headsetOutput()) {
        out->warn("window {}: not drawn while a headset takes the picture", windowId);
        return false;
    }
    VkSurfaceKHR surface = vk::createSurface(m_window, windowId, m_device->instance());
    if (!surface) {
        out->warn("window {}: no Vulkan surface", windowId);
        return false;
    }
    VkBool32 presents = VK_FALSE;
    vkGetPhysicalDeviceSurfaceSupportKHR(m_device->physicalDevice(), m_device->queueFamilies().presentFamily(), surface, &presents);
    if (!presents) {
        out->warn("window {}: this GPU's present queue cannot show it (another GPU's screen?)", windowId);
        vkDestroySurfaceKHR(m_device->instance(), surface, nullptr);
        return false;
    }
    // The canvas must fit one image and one viewport (the windows side by side).
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(m_device->physicalDevice(), &props);
    int w = 0, h = 0;
    m_window.framebufferSizeOf(windowId, w, h);
    const uint32_t wide = canvas().layout.size.width + static_cast<uint32_t>(std::max(0, w));
    const uint32_t most = std::min(props.limits.maxImageDimension2D, props.limits.maxViewportDimensions[0]);
    if (wide > most) {
        out->warn("window {}: the windows side by side would be {} pixels wide, this GPU draws at most {}", windowId, wide, most);
        vkDestroySurfaceKHR(m_device->instance(), surface, nullptr);
        return false;
    }
    auto wo = std::make_unique<WindowOutput>();
    wo->id = windowId;
    wo->surface = surface;
    try {
        wo->swapChain = std::make_unique<SwapChain>(*m_device, m_window, windowId, surface);
        if (m_swapChain->vsync()) {
            wo->swapChain->setVSync(true);
            wo->swapChain->recreate();
        }
    } catch (const std::exception& e) {
        out->warn("window {}: no swapchain ({})", windowId, e.what());
        wo->swapChain.reset();
        waitDeviceIdle(m_device->device()); // a swapchain it made before failing may be on the deferred list
        m_device->flushDeferred();
        vkDestroySurfaceKHR(m_device->instance(), surface, nullptr);
        return false;
    }
    VkSemaphoreCreateInfo semInfo{};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    for (VkSemaphore& sem : wo->imageAvailable) VK_CHECK(vkCreateSemaphore(m_device->device(), &semInfo, nullptr, &sem));
    if (wo->swapChain->imageFormat() != m_swapChain->imageFormat())
        out->info("window {}: colour format {} (main {}): its own tone map, no window overlay", windowId,
                  static_cast<int>(wo->swapChain->imageFormat()), static_cast<int>(m_swapChain->imageFormat()));
    out->info("window {}: drawn, {} x {} pixels", windowId, wo->swapChain->extent().width, wo->swapChain->extent().height);
    m_windowOutputs.push_back(std::move(wo));
    return true;
}

void VulkanRenderer::removeWindowOutput(int windowId) {
    for (auto it = m_windowOutputs.begin(); it != m_windowOutputs.end(); ++it) {
        if ((*it)->id != windowId) continue;
        // Once, when a window closes: everything its swapchain showed is done, its old swapchains (resizes) go first.
        waitDeviceIdle(m_device->device());
        m_device->flushDeferred();
        destroyWindowOutput(**it);
        m_windowOutputs.erase(it);
        return;
    }
}

void VulkanRenderer::destroyWindowOutput(WindowOutput& w) {
    VkDevice dev = m_device->device();
    w.postPipeline.reset();
    w.swapChain.reset();
    for (VkSemaphore s : w.renderFinished) vkDestroySemaphore(dev, s, nullptr);
    w.renderFinished.clear();
    for (VkSemaphore& s : w.imageAvailable) {
        if (s) vkDestroySemaphore(dev, s, nullptr);
        s = VK_NULL_HANDLE;
    }
    if (w.surface) vkDestroySurfaceKHR(m_device->instance(), w.surface, nullptr);
    w.surface = VK_NULL_HANDLE;
}

VkSemaphore VulkanRenderer::windowRenderFinished(WindowOutput& w, uint32_t image) {
    while (w.renderFinished.size() <= image) {
        VkSemaphoreCreateInfo semInfo{};
        semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        VkSemaphore sem = VK_NULL_HANDLE;
        VK_CHECK(vkCreateSemaphore(m_device->device(), &semInfo, nullptr, &sem));
        w.renderFinished.push_back(sem);
    }
    return w.renderFinished[image];
}

void VulkanRenderer::recreateWindowOutput(WindowOutput& w) {
    w.recreate = false;
    try {
        w.swapChain->recreate();
    } catch (const std::exception& e) {
        log::get("Renderer")->warn("window {}: swapchain not remade ({}), tried again next frame", w.id, e.what());
        w.recreate = true;
        return;
    }
    // As recreateSwapChain: a presentation on the old swapchain may still wait on these.
    if (!w.renderFinished.empty()) {
        std::vector<VkSemaphore> old;
        old.swap(w.renderFinished);
        VkDevice dev = m_device->device();
        m_device->deferDestroy([movedOld = std::move(old), dev] {
            for (VkSemaphore s : movedOld) vkDestroySemaphore(dev, s, nullptr);
        });
    }
}

// After the main window's image: each extra window's, with no wait (timeout 0). A window with no free image this
// frame (its screen still shows the last ones) skips the frame and shows the next; the main window never waits for it.
void VulkanRenderer::acquireWindowOutputs() {
    const bool active = canvasActive();
    for (auto& wp : m_windowOutputs) {
        WindowOutput& w = *wp;
        w.acquired = false;
        if (!active || m_window.minimizedOf(w.id)) continue;
        if (w.recreate || m_window.resizedOf(w.id)) {
            m_window.clearResizedOf(w.id);
            recreateWindowOutput(w);
        }
        if (!w.swapChain || w.swapChain->handle() == VK_NULL_HANDLE) continue;
        const VkResult r = vkAcquireNextImageKHR(m_device->device(), w.swapChain->handle(), 0, w.imageAvailable[static_cast<size_t>(m_currentFrame)],
                                                 VK_NULL_HANDLE, &w.imageIndex);
        if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) w.acquired = true;
        else if (r == VK_ERROR_OUT_OF_DATE_KHR) w.recreate = true;
        // VK_NOT_READY / VK_TIMEOUT: no free image yet.
    }
}

// Each extra window that holds an image this frame: its own pass, its part of the tone-mapped picture (the tone map's
// triangle over the whole canvas, shifted so the window's part lands on the image, which the scissor keeps), then
// what setWindowOverlay draws over it.
void VulkanRenderer::drawWindowOutputs(VkCommandBuffer cmd) {
    if (m_windowOutputs.empty() || !canvasActive()) return;
    const Canvas c = canvas();
    for (size_t i = 1; i < c.ids.size(); ++i) {
        WindowOutput& w = *m_windowOutputs[i - 1]; // canvas() lists them in this order
        if (!w.acquired) continue;
        const PixelRect& part = c.layout.windows[i];
        const VkExtent2D extent = w.swapChain->extent();
        std::array<VkClearValue, 2> clearValues{};
        clearValues[1].depthStencil = { 1.0f, 0 };
        VkRenderPassBeginInfo info{};
        info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        info.renderPass = w.swapChain->renderPass();
        info.framebuffer = w.swapChain->framebuffer(w.imageIndex);
        info.renderArea = { { 0, 0 }, extent };
        info.clearValueCount = static_cast<uint32_t>(clearValues.size());
        info.pClearValues = clearValues.data();
        vkCmdBeginRenderPass(cmd, &info, VK_SUBPASS_CONTENTS_INLINE);
        if (part.width > 0 && part.height > 0 && m_postSource != VK_NULL_HANDLE) {
            const VkViewport viewport{ -static_cast<float>(part.x), -static_cast<float>(part.y), static_cast<float>(c.layout.size.width),
                                       static_cast<float>(c.layout.size.height), 0.0f, 1.0f };
            vkCmdSetViewport(cmd, 0, 1, &viewport);
            const VkRect2D scissor{ { 0, 0 }, extent };
            vkCmdSetScissor(cmd, 0, 1, &scissor);
            const bool sameFormat = w.swapChain->imageFormat() == m_postFormat && m_postPipeline;
            Pipeline& pipeline = sameFormat ? *m_postPipeline
                                            : postPipelineFor(w.swapChain->renderPass(), w.swapChain->imageFormat(), w.postPipeline, w.postFormat);
            drawPostTriangle(cmd, pipeline, w.swapChain->encodesSrgb());
            if (m_windowOverlay && sameFormat) {
                setDisplayViewport(cmd, std::nullopt, extent);
                m_windowOverlay(w.id, cmd, extent);
            }
        }
        vkCmdEndRenderPass(cmd);
    }
}

void VulkanRenderer::presentWindowOutputs() {
    for (auto& wp : m_windowOutputs) {
        WindowOutput& w = *wp;
        if (!w.acquired) continue;
        w.acquired = false;
        VkSemaphore wait = windowRenderFinished(w, w.imageIndex);
        VkSwapchainKHR chain = w.swapChain->handle();
        VkPresentInfoKHR info{};
        info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        info.waitSemaphoreCount = 1;
        info.pWaitSemaphores = &wait;
        info.swapchainCount = 1;
        info.pSwapchains = &chain;
        info.pImageIndices = &w.imageIndex;
        const VkResult r = vkQueuePresentKHR(m_device->presentQueue(), &info);
        if (r == VK_SUCCESS || r == VK_SUBOPTIMAL_KHR) ++w.presents;
        if (r == VK_SUBOPTIMAL_KHR || r == VK_ERROR_OUT_OF_DATE_KHR) w.recreate = true;
        else if (r != VK_SUCCESS) log::get("Renderer")->warn("window {}: present failed ({})", w.id, static_cast<int>(r));
    }
}


} // namespace khy
