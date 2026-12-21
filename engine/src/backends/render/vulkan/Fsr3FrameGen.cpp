#include "Fsr3FrameGen.h"

#include "khy/Log.h"
#include "VulkanDevice.h"

#include <array>
#include <vector>

#if KHY_HAS_FSR3
#include <khy_names.h> // before the SDK: FSR 3.1's copies of the names FSR 2 also has
#include <sdk/backend/vk/ffx_vk.h>
#include <sdk/framegeneration/fsr3/include/ffx_frameinterpolation.h>
#include <sdk/framegeneration/fsr3/include/ffx_opticalflow.h>
#endif

#if KHY_HAS_FSR3
// The backend's descriptor pool holds pipelines for KHY_FFX_POOL_PASSES passes a context (ffx_vk.h, G459).
static_assert(FFX_FRAMEINTERPOLATION_PASS_COUNT <= KHY_FFX_POOL_PASSES && FFX_OPTICALFLOW_PASS_COUNT <= KHY_FFX_POOL_PASSES,
              "frame generation has more passes than ffx_vk.h's descriptor pool is sized for");
#endif

namespace khy {

#if KHY_HAS_FSR3

struct Fsr3FrameGen::Impl {
    VulkanDevice& device;
    VkDeviceContext deviceContext{}; // the backend keeps a pointer to it
    std::vector<unsigned char> scratch;
    FfxInterface backend{};
    // ~1 MB each on Linux (khy: twice the SDK's size): on the heap.
    std::unique_ptr<FfxFrameInterpolationContext> fi;
    std::unique_ptr<FfxOpticalflowContext> of;
    bool haveFi = false, haveOf = false, haveShared = false, failed = false;
    // Optical flow's two outputs, which frame interpolation reads: made through the
    // backend (as the SDK's FSR 3 does), in a context of their own.
    FfxUInt32 sharedContext = 0;
    FfxResourceInternal flowVector{}, flowScd{};
    VkExtent2D render{}, display{};
    VkFormat pictureFormat = VK_FORMAT_UNDEFINED;

    explicit Impl(VulkanDevice& d) : device(d) {}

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

bool Fsr3FrameGen::exists() { return true; }

Fsr3FrameGen::Fsr3FrameGen(VulkanDevice& device) : m(std::make_unique<Impl>(device)) {}

Fsr3FrameGen::~Fsr3FrameGen() { release(); }

void Fsr3FrameGen::release() {
    if (m->haveShared) {
        m->backend.fpDestroyResource(&m->backend, m->flowVector, m->sharedContext);
        m->backend.fpDestroyResource(&m->backend, m->flowScd, m->sharedContext);
        m->backend.fpDestroyBackendContext(&m->backend, m->sharedContext);
    }
    if (m->haveFi) ffxFrameInterpolationContextDestroy(m->fi.get());
    if (m->haveOf) ffxOpticalflowContextDestroy(m->of.get());
    m->haveFi = m->haveOf = m->haveShared = false;
}

bool Fsr3FrameGen::ensure(VkExtent2D r, VkExtent2D d, VkFormat format) {
    const bool same = r.width == m->render.width && r.height == m->render.height && d.width == m->display.width && d.height == m->display.height &&
                      format == m->pictureFormat;
    if (m->haveFi && same) return true;
    if (m->failed && same) return false;
    release();
    m->render = r;
    m->display = d;
    m->pictureFormat = format;
    m->failed = true; // until everything below is made
    auto fail = [&](const char* what, int err) {
        log::get("FSR3")->warn("FSR 3 frame generation: {} ({}); frames are not generated", what, err);
        release();
        return false;
    };
    // One backend for the three contexts: frame interpolation, optical flow, the shared images.
    constexpr size_t kContexts = FFX_FRAMEINTERPOLATION_CONTEXT_COUNT + FFX_OPTICALFLOW_CONTEXT_COUNT + 1;
    m->deviceContext = { m->device.device(), m->device.physicalDevice(), vkGetDeviceProcAddr };
    m->scratch.assign(ffxGetScratchMemorySizeVK(m->device.physicalDevice(), kContexts), 0);
    if (ffxGetInterfaceVK(&m->backend, ffxGetDeviceVK(&m->deviceContext), m->scratch.data(), m->scratch.size(), kContexts) != FFX_OK)
        return fail("no Vulkan backend on this device", 0);

    if (!m->of) m->of = std::make_unique<FfxOpticalflowContext>();
    FfxOpticalflowContextDescription ofDesc{};
    ofDesc.backendInterface = m->backend;
    ofDesc.resolution = { d.width, d.height };
    if (const FfxErrorCode err = ffxOpticalflowContextCreate(m->of.get(), &ofDesc); err != FFX_OK) return fail("optical flow", int(err));
    m->haveOf = true;

    if (!m->fi) m->fi = std::make_unique<FfxFrameInterpolationContext>();
    FfxFrameInterpolationContextDescription fiDesc{};
    fiDesc.backendInterface = m->backend;
    fiDesc.flags = 0; // render-size motion vectors in uv, not jittered, normal depth, tone-mapped (not HDR) picture
    fiDesc.maxRenderSize = { r.width, r.height };
    fiDesc.displaySize = { d.width, d.height };
    fiDesc.backBufferFormat = ffxGetSurfaceFormatVK(format);
    fiDesc.previousInterpolationSourceFormat = fiDesc.backBufferFormat; // it keeps last frame's picture itself
    if (const FfxErrorCode err = ffxFrameInterpolationContextCreate(m->fi.get(), &fiDesc); err != FFX_OK)
        return fail("frame interpolation", int(err));
    m->haveFi = true;

    FfxOpticalflowSharedResourceDescriptions ofShared{};
    if (const FfxErrorCode err = ffxOpticalflowGetSharedResourceDescriptions(m->of.get(), &ofShared); err != FFX_OK)
        return fail("optical flow's images", int(err));
    if (const FfxErrorCode err = m->backend.fpCreateBackendContext(&m->backend, FFX_EFFECT_SHAREDRESOURCES, nullptr, &m->sharedContext); err != FFX_OK)
        return fail("a context for the shared images", int(err));
    if (m->backend.fpCreateResource(&m->backend, &ofShared.opticalFlowVector, m->sharedContext, &m->flowVector) != FFX_OK ||
        m->backend.fpCreateResource(&m->backend, &ofShared.opticalFlowSCD, m->sharedContext, &m->flowScd) != FFX_OK) {
        m->backend.fpDestroyBackendContext(&m->backend, m->sharedContext);
        return fail("no memory for optical flow's images", 0);
    }
    m->haveShared = true;
    m->failed = false;
    log::get("FSR3")->info("FSR 3 frame generation: {}x{} rendered, {}x{} shown", r.width, r.height, d.width, d.height);
    return true;
}

bool Fsr3FrameGen::dispatch(VkCommandBuffer cmd, const Dispatch& in) {
    if (!m->haveFi || !m->haveOf || !m->haveShared) return false;
    const auto list = ffxGetCommandListVK(cmd);
    const FfxApiResource picture = m->resource(in.picture, L"khy picture", FFX_API_RESOURCE_STATE_COMPUTE_READ);
    const FfxApiResource flowVector = m->backend.fpGetResource(&m->backend, m->flowVector);
    const FfxApiResource flowScd = m->backend.fpGetResource(&m->backend, m->flowScd);

    FfxOpticalflowDispatchDescription of{};
    of.commandList = list;
    of.color = picture;
    of.opticalFlowVector = flowVector;
    of.opticalFlowSCD = flowScd;
    of.reset = in.reset;
    of.backbufferTransferFunction = FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
    of.minMaxLuminance = { 0.0f, 1.0f };
    if (const FfxErrorCode err = ffxOpticalflowContextDispatch(m->of.get(), &of); err != FFX_OK) {
        log::get("FSR3")->warn("FSR 3 frame generation: optical flow failed ({}); off", int(err));
        m->failed = true;
        release();
        return false;
    }

    FfxFrameInterpolationDispatchDescription fi{};
    fi.commandList = list;
    fi.displaySize = { in.output.extent.width, in.output.extent.height };
    fi.renderSize = { in.dilatedDepth.extent.width, in.dilatedDepth.extent.height };
    fi.currentBackBuffer = picture;
    fi.output = m->resource(in.output, L"khy generated", FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    fi.interpolationRect = { 0, 0, static_cast<int>(fi.displaySize.width), static_cast<int>(fi.displaySize.height) };
    // Asked for again, not reused from above: the first fpGetResource of a new image marks it
    // "content undefined" for whoever registers it. Optical flow has just written both, so
    // interpolation must get them without that mark (with it, the backend would start their
    // layout from undefined on the first frame: the content may be dropped, and SDK 2.x's
    // two-step transition for that case trips the validation layer).
    fi.opticalFlowVector = m->backend.fpGetResource(&m->backend, m->flowVector);
    fi.opticalFlowSceneChangeDetection = m->backend.fpGetResource(&m->backend, m->flowScd);
    fi.opticalFlowBufferSize = { (fi.displaySize.width + 7) / 8, (fi.displaySize.height + 7) / 8 };
    fi.opticalFlowScale = { 1.0f / static_cast<float>(fi.displaySize.width), 1.0f / static_cast<float>(fi.displaySize.height) };
    fi.opticalFlowBlockSize = 8;
    fi.cameraNear = in.nearPlane;
    fi.cameraFar = in.farPlane;
    fi.cameraFovAngleVertical = in.fovYRadians;
    fi.viewSpaceToMetersFactor = 1.0f;
    fi.frameTimeDelta = in.frameMs;
    fi.reset = in.reset;
    fi.backBufferTransferFunction = FFX_API_BACKBUFFER_TRANSFER_FUNCTION_SRGB;
    fi.minMaxLuminance[0] = 0.0f;
    fi.minMaxLuminance[1] = 1.0f;
    fi.frameID = in.frameId;
    fi.dilatedDepth = m->resource(in.dilatedDepth, L"khy dilated depth", FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    fi.dilatedMotionVectors = m->resource(in.dilatedMotion, L"khy dilated motion", FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    fi.reconstructedPrevDepth = m->resource(in.prevDepth, L"khy previous depth", FFX_API_RESOURCE_STATE_UNORDERED_ACCESS);
    if (const FfxErrorCode err = ffxFrameInterpolationDispatch(m->fi.get(), &fi); err != FFX_OK) {
        log::get("FSR3")->warn("FSR 3 frame generation: interpolation failed ({}); off", int(err));
        m->failed = true;
        release();
        return false;
    }
    return true;
}

#else // no FSR 3 in this build

struct Fsr3FrameGen::Impl {};
bool Fsr3FrameGen::exists() { return false; }
Fsr3FrameGen::Fsr3FrameGen(VulkanDevice&) {}
Fsr3FrameGen::~Fsr3FrameGen() = default;
void Fsr3FrameGen::release() {}
bool Fsr3FrameGen::ensure(VkExtent2D, VkExtent2D, VkFormat) { return false; }
bool Fsr3FrameGen::dispatch(VkCommandBuffer, const Dispatch&) { return false; }

#endif

} // namespace khy
