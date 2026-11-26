#include "Fsr2Pass.h"
#include "VulkanCommandList.h"
#include "QueueWait.h"

#include "Fsr3Upscaler.h"

#include "kke/Log.h"
#include "PipelineCache.h"
#include "ShaderUtils.h"
#include "VulkanCheck.h"
#include "VulkanDevice.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#if KKE_HAS_FSR2
#include <ffx_fsr2.h>
#include <ffx_fsr2_vk.h>
#endif

namespace kke {

#if KKE_HAS_FSR2

namespace {

struct Image {
    VkImage image = VK_NULL_HANDLE;
    VmaAllocation alloc = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
};

struct MotionPush {
    glm::mat4 toPrevious;
    glm::mat4 toCurrent;
};
static_assert(sizeof(MotionPush) <= 128, "push constants: the guaranteed minimum is 128 bytes");

void imageBarrier(VkCommandBuffer cmd, VkImage image, VkImageAspectFlags aspect, VkImageLayout from, VkImageLayout to, VkAccessFlags srcAccess,
                  VkAccessFlags dstAccess, VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage) {
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = srcAccess;
    b.dstAccessMask = dstAccess;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = image;
    b.subresourceRange = { aspect, 0, 1, 0, 1 };
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

} // namespace

struct Fsr2Pass::Impl {
    VulkanDevice& device;
    std::vector<unsigned char> scratch;
    FfxFsr2Context context{};
    bool haveContext = false;
    VkExtent2D render{}, display{};       // the images'
    VkExtent2D fsr2Render{}, fsr2Display{}; // the FSR 2 context's
    bool failed = false;
    std::unique_ptr<Fsr3Upscaler> fsr3;
    Image motion[Renderer::kMaxFramesInFlight], output[Renderer::kMaxFramesInFlight];
    uint32_t lastSlot = 0;
    // The motion vector pass.
    VkSampler nearest = VK_NULL_HANDLE;
    VkDescriptorSetLayout setLayout = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    VkDescriptorSet sets[Renderer::kMaxFramesInFlight] = {};
    // The object motion pass: a render pass over the motion image with the scene's depth.
    VkRenderPass objectPass = VK_NULL_HANDLE;
    VkFormat objectPassDepth = VK_FORMAT_UNDEFINED;
    VkFramebuffer framebuffers[Renderer::kMaxFramesInFlight] = {};
    VkImageView framebufferDepth[Renderer::kMaxFramesInFlight] = {};

    explicit Impl(VulkanDevice& d) : device(d) {}

    void destroyFramebuffers() {
        for (uint32_t i = 0; i < Renderer::kMaxFramesInFlight; ++i) {
            if (framebuffers[i]) vkDestroyFramebuffer(device.device(), framebuffers[i], nullptr);
            framebuffers[i] = VK_NULL_HANDLE;
            framebufferDepth[i] = VK_NULL_HANDLE;
        }
    }
    VkRenderPass renderPass(VkFormat depthFormat) {
        if (objectPass && objectPassDepth == depthFormat) return objectPass;
        destroyFramebuffers();
        if (objectPass) vkDestroyRenderPass(device.device(), objectPass, nullptr);
        std::array<VkAttachmentDescription, 2> a{};
        a[0].format = VK_FORMAT_R16G16_SFLOAT;
        a[0].samples = VK_SAMPLE_COUNT_1_BIT;
        a[0].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD; // the camera's motion stays where no object is
        a[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        a[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        a[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        a[0].initialLayout = VK_IMAGE_LAYOUT_GENERAL;
        a[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        a[1].format = depthFormat;
        a[1].samples = VK_SAMPLE_COUNT_1_BIT;
        a[1].loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        a[1].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        a[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        a[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_STORE;
        a[1].initialLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        a[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        VkAttachmentReference color{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkAttachmentReference depth{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &color;
        sub.pDepthStencilAttachment = &depth;
        std::array<VkSubpassDependency, 2> dep{};
        dep[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        dep[0].dstSubpass = 0;
        dep[0].srcStageMask = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        dep[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dep[0].srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        dep[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        // Out to the upscaler's compute, which samples the motion vectors: the
        // pass's last layout change (to SHADER_READ_ONLY) and its writes come
        // before that. Left implicit, the change only reaches BOTTOM_OF_PIPE
        // and the compute could read the image mid-change (sync validation's
        // READ_AFTER_WRITE on vkCmdEndRenderPass's transition).
        dep[1].srcSubpass = 0;
        dep[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        dep[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dep[1].dstStageMask = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        dep[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        dep[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        VkRenderPassCreateInfo ri{};
        ri.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        ri.attachmentCount = static_cast<uint32_t>(a.size());
        ri.pAttachments = a.data();
        ri.subpassCount = 1;
        ri.pSubpasses = &sub;
        ri.dependencyCount = static_cast<uint32_t>(dep.size());
        ri.pDependencies = dep.data();
        VK_CHECK(vkCreateRenderPass(device.device(), &ri, nullptr, &objectPass));
        objectPassDepth = depthFormat;
        return objectPass;
    }

    Image makeImage(VkExtent2D extent, VkFormat format, VkImageUsageFlags extraUsage = 0) {
        Image img;
        VkImageCreateInfo ii{};
        ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ii.imageType = VK_IMAGE_TYPE_2D;
        ii.extent = { extent.width, extent.height, 1 };
        ii.mipLevels = 1;
        ii.arrayLayers = 1;
        ii.format = format;
        ii.tiling = VK_IMAGE_TILING_OPTIMAL;
        ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        ii.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | extraUsage;
        ii.samples = VK_SAMPLE_COUNT_1_BIT;
        VmaAllocationCreateInfo ai{};
        ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        VK_CHECK(vmaCreateImage(device.allocator(), &ii, &ai, &img.image, &img.alloc, nullptr));
        VkImageViewCreateInfo vi{};
        vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        vi.image = img.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = format;
        vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VK_CHECK(vkCreateImageView(device.device(), &vi, nullptr, &img.view));
        return img;
    }
    void destroy(Image& img) {
        if (img.view) vkDestroyImageView(device.device(), img.view, nullptr);
        if (img.image) vmaDestroyImage(device.allocator(), img.image, img.alloc);
        img = Image{};
    }
    void destroyFsr2() {
        if (haveContext) ffxFsr2ContextDestroy(&context);
        haveContext = false;
    }
    void destroySized() {
        destroyFramebuffers();
        destroyFsr2();
        if (fsr3) fsr3->release();
        for (Image& i : motion) destroy(i);
        for (Image& i : output) destroy(i);
    }

    static bool same(VkExtent2D a, VkExtent2D b) { return a.width == b.width && a.height == b.height; }

    // The motion and output images for these sizes, and the chosen upscaler's context (the other one let go).
    bool ensure(VkExtent2D r, VkExtent2D d, bool useFsr3) {
        if (!motion[0].image || !same(r, render) || !same(d, display)) {
            waitDeviceIdle(device.device());
            destroySized();
            render = r;
            display = d;
            for (Image& i : motion) i = makeImage(r, VK_FORMAT_R16G16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT); // the object motion pass draws into it
            for (Image& i : output) i = makeImage(d, VulkanRenderer::kSceneColorFormat);
        }
        if (useFsr3) {
            if (haveContext) {
                waitDeviceIdle(device.device());
                destroyFsr2();
            }
            if (!fsr3) fsr3 = std::make_unique<Fsr3Upscaler>(device);
            return fsr3->ensure(r, d);
        }
        if (fsr3) {
            waitDeviceIdle(device.device());
            fsr3->release();
        }
        return ensureFsr2(r, d);
    }

    bool ensureFsr2(VkExtent2D r, VkExtent2D d) {
        if (haveContext && same(r, fsr2Render) && same(d, fsr2Display)) return true;
        if (failed && same(r, fsr2Render) && same(d, fsr2Display)) return false;
        waitDeviceIdle(device.device());
        destroyFsr2();
        fsr2Render = r;
        fsr2Display = d;
        scratch.assign(ffxFsr2GetScratchMemorySizeVK(device.physicalDevice()), 0);
        FfxFsr2ContextDescription desc{};
        if (ffxFsr2GetInterfaceVK(&desc.callbacks, scratch.data(), scratch.size(), device.physicalDevice(), vkGetDeviceProcAddr) != FFX_OK) {
            log::get("FSR2")->warn("FSR 2: no Vulkan backend on this device; FSR 1 instead");
            failed = true;
            return false;
        }
        desc.device = ffxGetDeviceVK(device.device());
        desc.maxRenderSize = { r.width, r.height };
        desc.displaySize = { d.width, d.height };
        desc.flags = FFX_FSR2_ENABLE_HIGH_DYNAMIC_RANGE | FFX_FSR2_ENABLE_AUTO_EXPOSURE;
        const FfxErrorCode err = ffxFsr2ContextCreate(&context, &desc);
        if (err != FFX_OK) {
            log::get("FSR2")->warn("FSR 2: context failed ({}); FSR 1 instead", int(err));
            failed = true;
            return false;
        }
        haveContext = true;
        failed = false;
        log::get("FSR2")->info("FSR 2: {}x{} -> {}x{}", r.width, r.height, d.width, d.height);
        return true;
    }

    void makeMotionPass() {
        VkDevice dev = device.device();
        VkSamplerCreateInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
        si.magFilter = si.minFilter = VK_FILTER_NEAREST;
        si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VK_CHECK(vkCreateSampler(dev, &si, nullptr, &nearest));
        const std::array<VkDescriptorSetLayoutBinding, 2> b{ {
            { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
            { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr },
        } };
        VkDescriptorSetLayoutCreateInfo li{};
        li.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        li.bindingCount = static_cast<uint32_t>(b.size());
        li.pBindings = b.data();
        VK_CHECK(vkCreateDescriptorSetLayout(dev, &li, nullptr, &setLayout));
        VkPushConstantRange range{ VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(MotionPush) };
        VkPipelineLayoutCreateInfo pl{};
        pl.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        pl.setLayoutCount = 1;
        pl.pSetLayouts = &setLayout;
        pl.pushConstantRangeCount = 1;
        pl.pPushConstantRanges = &range;
        VK_CHECK(vkCreatePipelineLayout(dev, &pl, nullptr, &layout));
        constexpr uint32_t n = Renderer::kMaxFramesInFlight;
        const std::array<VkDescriptorPoolSize, 2> sizes{ { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, n }, { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, n } } };
        VkDescriptorPoolCreateInfo pi{};
        pi.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        pi.maxSets = n;
        pi.poolSizeCount = static_cast<uint32_t>(sizes.size());
        pi.pPoolSizes = sizes.data();
        VK_CHECK(vkCreateDescriptorPool(dev, &pi, nullptr, &pool));
        std::array<VkDescriptorSetLayout, n> layouts;
        layouts.fill(setLayout);
        VkDescriptorSetAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        ai.descriptorPool = pool;
        ai.descriptorSetCount = n;
        ai.pSetLayouts = layouts.data();
        VK_CHECK(vkAllocateDescriptorSets(dev, &ai, sets));
        VkShaderModule comp = loadShaderModule(device, "shaders/motion_vectors.comp.spv");
        VkComputePipelineCreateInfo cp{};
        cp.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        cp.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        cp.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cp.stage.module = comp;
        cp.stage.pName = "main";
        cp.layout = layout;
        VK_CHECK(pipelinecache::createCompute(dev, &cp, &pipeline));
        vkDestroyShaderModule(dev, comp, nullptr);
    }
};

bool Fsr2Pass::exists() { return true; }

Fsr2Pass::Fsr2Pass(VulkanDevice& device) : m(std::make_unique<Impl>(device)) { m->makeMotionPass(); }

Fsr2Pass::~Fsr2Pass() {
    VkDevice dev = m->device.device();
    waitDeviceIdle(dev);
    m->destroySized();
    if (m->objectPass) vkDestroyRenderPass(dev, m->objectPass, nullptr);
    if (m->pipeline) vkDestroyPipeline(dev, m->pipeline, nullptr);
    if (m->pool) vkDestroyDescriptorPool(dev, m->pool, nullptr);
    if (m->layout) vkDestroyPipelineLayout(dev, m->layout, nullptr);
    if (m->setLayout) vkDestroyDescriptorSetLayout(dev, m->setLayout, nullptr);
    if (m->nearest) vkDestroySampler(dev, m->nearest, nullptr);
}

glm::vec2 Fsr2Pass::jitter(uint32_t index, VkExtent2D render, VkExtent2D display) {
    const int32_t phases = ffxFsr2GetJitterPhaseCount(static_cast<int32_t>(render.width), static_cast<int32_t>(display.width));
    float x = 0.0f, y = 0.0f;
    ffxFsr2GetJitterOffset(&x, &y, static_cast<int32_t>(index % static_cast<uint32_t>(std::max(phases, 1))), phases);
    return { x, y };
}

// After the upscaler: it leaves its inputs as it read them, so the depth goes
// back for the passes after, and the output is made ready for the tone map.
void Fsr2Pass::finish(VkCommandBuffer cmd, VkImage depth, VkImageAspectFlags depthAspect, VkImage output) {
    imageBarrier(cmd, depth, depthAspect, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
                 VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    imageBarrier(cmd, output, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL, VK_ACCESS_SHADER_WRITE_BIT,
                 VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
}

bool Fsr2Pass::record(VkCommandBuffer cmd, uint32_t frameSlot, const Frame& f) {
    if (!m->ensure(f.render, f.display, f.fsr3)) return false;
    const uint32_t s = frameSlot % Renderer::kMaxFramesInFlight;
    m->lastSlot = s;
    Image& mv = m->motion[s];
    Image& out = m->output[s];
    const VkImageAspectFlags depthAspect = VK_IMAGE_ASPECT_DEPTH_BIT | (f.depthHasStencil ? VK_IMAGE_ASPECT_STENCIL_BIT : 0);

    // Motion vectors from the depth and the cameras (the depth read where it is, DEPTH_STENCIL_READ_ONLY).
    const VkDescriptorImageInfo depthInfo{ m->nearest, f.depthView, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
    const VkDescriptorImageInfo mvInfo{ VK_NULL_HANDLE, mv.view, VK_IMAGE_LAYOUT_GENERAL };
    std::array<VkWriteDescriptorSet, 2> w{};
    for (uint32_t i = 0; i < 2; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstSet = m->sets[s];
        w[i].dstBinding = i;
        w[i].descriptorCount = 1;
    }
    w[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    w[0].pImageInfo = &depthInfo;
    w[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
    w[1].pImageInfo = &mvInfo;
    vkUpdateDescriptorSets(m->device.device(), static_cast<uint32_t>(w.size()), w.data(), 0, nullptr);
    imageBarrier(cmd, mv.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_SHADER_WRITE_BIT,
                 VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m->pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, m->layout, 0, 1, &m->sets[s], 0, nullptr);
    const glm::mat4 invJittered = glm::inverse(f.jitteredViewProj);
    const MotionPush push{ f.previousViewProj * invJittered, f.viewProj * invJittered };
    vkCmdPushConstants(cmd, m->layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(push), &push);
    vkCmdDispatch(cmd, (f.render.width + 7) / 8, (f.render.height + 7) / 8, 1);
    if (f.objects && f.depthFullView) {
        // Then the objects that moved by themselves, over the camera's motion (ENG-F14).
        const auto rp = m->renderPass(f.depthFormat);
        if (!m->framebuffers[s] || m->framebufferDepth[s] != f.depthFullView) {
            if (m->framebuffers[s]) vkDestroyFramebuffer(m->device.device(), m->framebuffers[s], nullptr);
            const std::array<VkImageView, 2> views{ mv.view, f.depthFullView };
            VkFramebufferCreateInfo fi{};
            fi.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            fi.renderPass = rp;
            fi.attachmentCount = 2;
            fi.pAttachments = views.data();
            fi.width = f.render.width;
            fi.height = f.render.height;
            fi.layers = 1;
            VK_CHECK(vkCreateFramebuffer(m->device.device(), &fi, nullptr, &m->framebuffers[s]));
            m->framebufferDepth[s] = f.depthFullView;
        }
        VkRenderPassBeginInfo bi{};
        bi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        bi.renderPass = rp;
        bi.framebuffer = m->framebuffers[s];
        bi.renderArea = { { 0, 0 }, f.render };
        vkCmdBeginRenderPass(cmd, &bi, VK_SUBPASS_CONTENTS_INLINE);
        const VkViewport vp{ 0.0f, 0.0f, float(f.render.width), float(f.render.height), 0.0f, 1.0f };
        const VkRect2D sc{ { 0, 0 }, f.render };
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        rhi::VulkanCommandList list(cmd);
        Renderer::ObjectMotionPass op;
        op.list = &list;
        op.pass = { rhi::VulkanCommandList::toHandle(rp) };
        op.size = { f.render.width, f.render.height };
        op.frameSlot = frameSlot;
        op.jitteredViewProj = f.jitteredViewProj;
        op.previousViewProj = f.previousViewProj;
        op.jitterNdc = glm::vec2(2.0f * f.jitterPixels.x / float(f.render.width), 2.0f * f.jitterPixels.y / float(f.render.height));
        f.objects(op);
        vkCmdEndRenderPass(cmd);
    } else {
        imageBarrier(cmd, mv.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_ACCESS_SHADER_WRITE_BIT,
                     VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    }
    // The depth as the upscaler reads it (a sampled image in SHADER_READ_ONLY), back after.
    imageBarrier(cmd, f.depth, depthAspect, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_SHADER_READ_BIT,
                 VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    imageBarrier(cmd, mv.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                 VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT,
                 VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);
    // The output, written whole by the upscaler.
    imageBarrier(cmd, out.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL, 0, VK_ACCESS_SHADER_WRITE_BIT,
                 VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

    if (f.fsr3) {
        Fsr3Upscaler::Dispatch d;
        d.color = { f.color, VulkanRenderer::kSceneColorFormat, f.render, VK_IMAGE_USAGE_SAMPLED_BIT };
        d.depth = { f.depth, f.depthFormat, f.render, VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT };
        d.motion = { mv.image, VK_FORMAT_R16G16_SFLOAT, f.render, VK_IMAGE_USAGE_SAMPLED_BIT };
        d.output = { out.image, VulkanRenderer::kSceneColorFormat, f.display, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT };
        d.jitterX = f.jitterPixels.x;
        d.jitterY = f.jitterPixels.y;
        d.sharpness = f.sharpness;
        d.frameMs = f.frameMs;
        d.nearPlane = f.nearPlane;
        d.farPlane = f.farPlane;
        d.fovYRadians = f.fovYRadians;
        d.reset = f.reset;
        const bool ok = m->fsr3->dispatch(cmd, d);
        finish(cmd, f.depth, depthAspect, out.image);
        return ok;
    }

    FfxFsr2DispatchDescription d{};
    d.commandList = ffxGetCommandListVK(cmd);
    d.color = ffxGetTextureResourceVK(&m->context, f.color, f.colorView, f.render.width, f.render.height, VulkanRenderer::kSceneColorFormat, L"kke color",
                                      FFX_RESOURCE_STATE_COMPUTE_READ);
    d.depth = ffxGetTextureResourceVK(&m->context, f.depth, f.depthView, f.render.width, f.render.height, f.depthFormat, L"kke depth",
                                      FFX_RESOURCE_STATE_COMPUTE_READ);
    d.motionVectors = ffxGetTextureResourceVK(&m->context, mv.image, mv.view, f.render.width, f.render.height, VK_FORMAT_R16G16_SFLOAT,
                                              L"kke motion", FFX_RESOURCE_STATE_COMPUTE_READ);
    d.output = ffxGetTextureResourceVK(&m->context, out.image, out.view, f.display.width, f.display.height, VulkanRenderer::kSceneColorFormat,
                                       L"kke upscaled", FFX_RESOURCE_STATE_UNORDERED_ACCESS);
    d.jitterOffset = { f.jitterPixels.x, f.jitterPixels.y };
    d.motionVectorScale = { static_cast<float>(f.render.width), static_cast<float>(f.render.height) }; // ours are in uv
    d.renderSize = { f.render.width, f.render.height };
    d.enableSharpening = f.sharpness > 0.0f;
    d.sharpness = f.sharpness;
    d.frameTimeDelta = f.frameMs;
    d.preExposure = 1.0f;
    d.reset = f.reset;
    d.cameraNear = f.nearPlane;
    d.cameraFar = f.farPlane;
    d.cameraFovAngleVertical = f.fovYRadians;
    d.viewSpaceToMetersFactor = 1.0f;
    const FfxErrorCode err = ffxFsr2ContextDispatch(&m->context, &d);
    finish(cmd, f.depth, depthAspect, out.image);
    if (err != FFX_OK) {
        log::get("FSR2")->warn("FSR 2: dispatch failed ({}); FSR 1 instead", int(err));
        m->failed = true;
        return false;
    }
    return true;
}

VkImageView Fsr2Pass::output() const { return m->output[m->lastSlot].view; }
VkImage Fsr2Pass::outputImage() const { return m->output[m->lastSlot].image; }
const Fsr3Upscaler* Fsr2Pass::fsr3() const { return m->fsr3.get(); }

#else // no FSR 2 in this build

struct Fsr2Pass::Impl {};
bool Fsr2Pass::exists() { return false; }
Fsr2Pass::Fsr2Pass(VulkanDevice&) {}
Fsr2Pass::~Fsr2Pass() = default;
glm::vec2 Fsr2Pass::jitter(uint32_t, VkExtent2D, VkExtent2D) { return glm::vec2(0.0f); }
bool Fsr2Pass::record(VkCommandBuffer, uint32_t, const Frame&) { return false; }
VkImageView Fsr2Pass::output() const { return VK_NULL_HANDLE; }
VkImage Fsr2Pass::outputImage() const { return VK_NULL_HANDLE; }
const Fsr3Upscaler* Fsr2Pass::fsr3() const { return nullptr; }

#endif

} // namespace kke
