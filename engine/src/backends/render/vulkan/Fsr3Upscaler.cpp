#include "Fsr3Upscaler.h"

#include "khy/Log.h"
#include "VulkanDevice.h"

#include <array>
#include <vector>

#if KHY_HAS_FSR3
#include <khy_names.h> // before the SDK: FSR 3.1's copies of the names FSR 2 also has
#include <sdk/backend/vk/ffx_vk.h>
#include <sdk/upscalers/fsr3/include/ffx_fsr3upscaler.h>
#endif

#if KHY_HAS_FSR3
// The backend's descriptor pool holds pipelines for KHY_FFX_POOL_PASSES passes a context (ffx_vk.h, G459).
static_assert(FFX_FSR3UPSCALER_PASS_COUNT <= KHY_FFX_POOL_PASSES, "FSR 3.1 has more passes than ffx_vk.h's descriptor pool is sized for");
#endif

namespace khy {

#if KHY_HAS_FSR3

struct Fsr3Upscaler::Impl {
    VulkanDevice& device;
    VkDeviceContext deviceContext{}; // the backend keeps a pointer to it
    std::vector<unsigned char> scratch;
    std::unique_ptr<FfxFsr3UpscalerContext> context; // ~1 MB: on the heap
    bool haveContext = false, failed = false;
    VkExtent2D render{}, display{};
    // The three images 3.1 shares with frame generation, which the app owns
    // (ffxFsr3UpscalerGetSharedResourceDescriptions): dilated depth, dilated
    // motion, reconstructed previous depth. Render size, kept in GENERAL.
    struct Shared {
        VkImage image = VK_NULL_HANDLE;
        VmaAllocation alloc = VK_NULL_HANDLE;
    };
    std::array<Shared, 3> shared{};
    static constexpr std::array<VkFormat, 3> kSharedFormats{ VK_FORMAT_R32_SFLOAT, VK_FORMAT_R16G16_SFLOAT, VK_FORMAT_R32_UINT };
    static constexpr VkImageUsageFlags kSharedUsage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT; // 3.1 clears them
    bool sharedFresh = false; // still UNDEFINED

    explicit Impl(VulkanDevice& d) : device(d) {}

    void makeShared(VkExtent2D r) {
        for (size_t i = 0; i < shared.size(); ++i) {
            VkImageCreateInfo ii{};
            ii.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
            ii.imageType = VK_IMAGE_TYPE_2D;
            ii.extent = { r.width, r.height, 1 };
            ii.mipLevels = 1;
            ii.arrayLayers = 1;
            ii.format = kSharedFormats[i];
            ii.tiling = VK_IMAGE_TILING_OPTIMAL;
            ii.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            ii.usage = kSharedUsage;
            ii.samples = VK_SAMPLE_COUNT_1_BIT;
            VmaAllocationCreateInfo ai{};
            ai.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
            if (vmaCreateImage(device.allocator(), &ii, &ai, &shared[i].image, &shared[i].alloc, nullptr) != VK_SUCCESS) shared[i] = Shared{};
        }
        sharedFresh = true;
    }
    void destroyShared() {
        for (Shared& s : shared)
            if (s.image) vmaDestroyImage(device.allocator(), s.image, s.alloc);
        shared = {};
    }

    FfxApiResource resource(const Image& img, const wchar_t* name, FfxApiResourceState state) const {
        VkImageCreateInfo ci{};
        ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.format = img.format;
        ci.extent = { img.extent.width, img.extent.height, 1 };
        ci.mipLevels = 1;
        ci.arrayLayers = 1;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.usage = img.usage;
        const FfxApiResourceUsage extra = state == FFX_API_RESOURCE_STATE_UNORDERED_ACCESS ? FFX_API_RESOURCE_USAGE_UAV : FFX_API_RESOURCE_USAGE_READ_ONLY;
        return ffxGetResourceVK(reinterpret_cast<void*>(img.image), ffxGetImageResourceDescriptionVK(img.image, ci, extra), name, state);
    }
};

bool Fsr3Upscaler::exists() { return true; }

Fsr3Upscaler::Fsr3Upscaler(VulkanDevice& device) : m(std::make_unique<Impl>(device)) {}

Fsr3Upscaler::~Fsr3Upscaler() { release(); }

void Fsr3Upscaler::release() {
    if (m->haveContext) ffxFsr3UpscalerContextDestroy(m->context.get());
    m->haveContext = false;
    m->destroyShared();
}

bool Fsr3Upscaler::ensure(VkExtent2D r, VkExtent2D d) {
    if (m->haveContext && r.width == m->render.width && r.height == m->render.height && d.width == m->display.width && d.height == m->display.height)
        return true;
    if (m->failed && r.width == m->render.width && d.width == m->display.width) return false;
    release();
    m->render = r;
    m->display = d;
    VkPhysicalDeviceFeatures features{};
    vkGetPhysicalDeviceFeatures(m->device.physicalDevice(), &features);
    if (!features.shaderStorageImageWriteWithoutFormat) { // VulkanDevice turns it on where it exists
        log::get("FSR3")->info("FSR 3.1: needs shaderStorageImageWriteWithoutFormat; FSR 2 instead");
        m->failed = true;
        return false;
    }
    m->deviceContext = { m->device.device(), m->device.physicalDevice(), vkGetDeviceProcAddr };
    m->scratch.assign(ffxGetScratchMemorySizeVK(m->device.physicalDevice(), FFX_FSR3UPSCALER_CONTEXT_COUNT), 0);
    if (!m->context) m->context = std::make_unique<FfxFsr3UpscalerContext>();
    FfxFsr3UpscalerContextDescription desc{};
    if (ffxGetInterfaceVK(&desc.backendInterface, ffxGetDeviceVK(&m->deviceContext), m->scratch.data(), m->scratch.size(), FFX_FSR3UPSCALER_CONTEXT_COUNT) !=
        FFX_OK) {
        log::get("FSR3")->warn("FSR 3.1: no Vulkan backend on this device; FSR 2 instead");
        m->failed = true;
        return false;
    }
    desc.maxRenderSize = { r.width, r.height };
    desc.maxUpscaleSize = { d.width, d.height };
    desc.flags = FFX_FSR3UPSCALER_ENABLE_HIGH_DYNAMIC_RANGE | FFX_FSR3UPSCALER_ENABLE_AUTO_EXPOSURE;
    const FfxErrorCode err = ffxFsr3UpscalerContextCreate(m->context.get(), &desc);
    if (err != FFX_OK) {
        log::get("FSR3")->warn("FSR 3.1: context failed ({}); FSR 2 instead", int(err));
        m->failed = true;
        return false;
    }
    m->haveContext = true;
    m->failed = false;
    m->makeShared(r);
    if (!m->shared[0].image || !m->shared[1].image || !m->shared[2].image) {
        log::get("FSR3")->warn("FSR 3.1: no memory for its images; FSR 2 instead");
        release();
        m->failed = true;
        return false;
    }
    log::get("FSR3")->info("FSR 3.1: {}x{} -> {}x{}", r.width, r.height, d.width, d.height);
    return true;
}

bool Fsr3Upscaler::dispatch(VkCommandBuffer cmd, const Dispatch& in) {
    if (!m->haveContext) return false;
    if (m->sharedFresh) {
        std::array<VkImageMemoryBarrier, 3> b{};
        for (size_t i = 0; i < b.size(); ++i) {
            b[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
            b[i].dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            b[i].oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
            b[i].newLayout = VK_IMAGE_LAYOUT_GENERAL;
            b[i].srcQueueFamilyIndex = b[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            b[i].image = m->shared[i].image;
            b[i].subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        }
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, 0, 0, nullptr, 0, nullptr,
                             static_cast<uint32_t>(b.size()), b.data());
        m->sharedFresh = false;
    }
    FfxFsr3UpscalerDispatchDescription d{};
    d.commandList = ffxGetCommandListVK(cmd);
    d.color = m->resource(in.color, L"khy color", FFX_API_RESOURCE_STATE_COMPUTE_READ);
    d.depth = m->resource(in.depth, L"khy depth", FFX_API_RESOURCE_STATE_COMPUTE_READ);
    d.motionVectors = m->resource(in.motion, L"khy motion", FFX_API_RESOURCE_STATE_COMPUTE_READ);
    d.output = m->resource(in.output, L"khy upscaled", FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    const Image sharedImg[3] = { { m->shared[0].image, Impl::kSharedFormats[0], m->render, Impl::kSharedUsage },
                                 { m->shared[1].image, Impl::kSharedFormats[1], m->render, Impl::kSharedUsage },
                                 { m->shared[2].image, Impl::kSharedFormats[2], m->render, Impl::kSharedUsage } };
    d.dilatedDepth = m->resource(sharedImg[0], L"khy dilated depth", FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    d.dilatedMotionVectors = m->resource(sharedImg[1], L"khy dilated motion", FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    d.reconstructedPrevNearestDepth = m->resource(sharedImg[2], L"khy previous depth", FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    d.jitterOffset = { in.jitterX, in.jitterY };
    d.motionVectorScale = { static_cast<float>(in.color.extent.width), static_cast<float>(in.color.extent.height) }; // ours are in uv
    d.renderSize = { in.color.extent.width, in.color.extent.height };
    d.upscaleSize = { in.output.extent.width, in.output.extent.height };
    d.enableSharpening = in.sharpness > 0.0f;
    d.sharpness = in.sharpness;
    d.frameTimeDelta = in.frameMs;
    d.preExposure = 1.0f;
    d.reset = in.reset;
    d.cameraNear = in.nearPlane;
    d.cameraFar = in.farPlane;
    d.cameraFovAngleVertical = in.fovYRadians;
    d.viewSpaceToMetersFactor = 1.0f;
    const FfxErrorCode err = ffxFsr3UpscalerContextDispatch(m->context.get(), &d);
    if (err != FFX_OK) {
        log::get("FSR3")->warn("FSR 3.1: dispatch failed ({}); FSR 2 instead", int(err));
        m->failed = true;
        return false;
    }
    return true;
}

bool Fsr3Upscaler::sharedImages(Image out[3]) const {
    if (!m->haveContext) return false;
    for (size_t i = 0; i < 3; ++i) out[i] = { m->shared[i].image, Impl::kSharedFormats[i], m->render, Impl::kSharedUsage };
    return true;
}

#else // no FSR 3.1 in this build

struct Fsr3Upscaler::Impl {};
bool Fsr3Upscaler::exists() { return false; }
Fsr3Upscaler::Fsr3Upscaler(VulkanDevice&) {}
Fsr3Upscaler::~Fsr3Upscaler() = default;
void Fsr3Upscaler::release() {}
bool Fsr3Upscaler::ensure(VkExtent2D, VkExtent2D) { return false; }
bool Fsr3Upscaler::dispatch(VkCommandBuffer, const Dispatch&) { return false; }
bool Fsr3Upscaler::sharedImages(Image[3]) const { return false; }

#endif

} // namespace khy
