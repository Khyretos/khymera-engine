#pragma once

#include <volk.h>
#include <vk_mem_alloc.h>
#include <unordered_map>
#include <utility>
#include <vector>
#include <optional>
#include <cstdint>
#include <functional>
#include <mutex>
#include <memory>
#include <stdexcept>
#include <string>

#if KHY_ENABLE_GPU_PROFILER
// VulkanProfiler's extension header (see docs/HISTORY.md "GPU profiler
// (VulkanProfiler) integration") — only required when this build option
// is actually on. A default build never needs this header to exist, so
// it never needs the layer installed just to compile.
#include <VkProfilerEXT.h>
#endif

namespace khy {

class Window;
class UploadQueue;

// What a VR headset's runtime needs of the Vulkan device (khy/Xr.h, ENG-F20):
// its instance and device extensions, and the GPU the headset is plugged
// into. Set before the Application (and so the device) is made; empty =
// the usual device. Extensions the driver lacks are left out and logged.
struct VulkanDeviceNeeds {
    std::vector<std::string> instanceExtensions;
    std::vector<std::string> deviceExtensions;
    // Given the new instance, the GPU to use (VK_NULL_HANDLE = pick as usual).
    std::function<VkPhysicalDevice(VkInstance)> physicalDevice;
};
// Says what the device must support before it is made.
void setVulkanDeviceNeeds(VulkanDeviceNeeds needs);
// What the device must support.
const VulkanDeviceNeeds& vulkanDeviceNeeds();

// Instance extensions to add so a device extension that an implicit layer
// forces on stays valid. The Gamescope WSI layer ("Forcing on
// VK_EXT_swapchain_maintenance1") turns that device extension on for every
// device, and it requires VK_EXT_surface_maintenance1 on the instance (which
// in turn requires VK_KHR_get_surface_capabilities2 and VK_KHR_surface).
// Without them validation gives 2 errors and 17 warnings (row 123). Returns
// the names from `available` that `enabled` lacks, only when the whole set is
// there and VK_KHR_surface is enabled (a windowed instance); else nothing.
std::vector<const char*> surfaceMaintenanceExtensions(const std::vector<std::string>& available, const std::vector<const char*>& enabled);

// An instance layer that is nice to have but must never stop the engine (the
// GPU profiler, VK_LAYER_PROFILER_unified). A layer can be listed by
// vkEnumerateInstanceLayerProperties (its manifest is registered) and still
// make vkCreateInstance fail (VK_ERROR_LAYER_NOT_PRESENT, -6: no working
// library behind the manifest). Then the instance is made once more without
// it, without `layerExtension` (an extension only the layer needed; may be
// null) and with `retryNext` as pNext (the chain without the layer's
// settings). The caller's arrays are not changed.
struct OptionalLayerResult {
    VkResult result = VK_SUCCESS;    // of the instance that counts (the retry, when there was one)
    VkResult withLayer = VK_SUCCESS; // of the first try, with the layer
    bool dropped = false;            // the layer was left out after the first try failed
};
// Makes the Vulkan instance with a layer if it is there, and says whether it was.
OptionalLayerResult createInstanceWithOptionalLayer(const VkInstanceCreateInfo& info, const char* layer, const char* layerExtension,
                                                    const void* retryNext, VkInstance* out);
// The one log line for an optional layer that was skipped: info level, so it
// stays out of the editor's Problems (it is the machine's broken install, not
// a problem in the game), and only the first time per process. True when it
// wrote the line.
bool noteSkippedLayer(const char* layer, VkResult withLayer);

// Which queue families the GPU has: graphics, present and, if it has one, compute.
struct QueueFamilyIndices {
    std::optional<uint32_t> graphics;
    std::optional<uint32_t> present;
    // A queue for compute work of its own (khy::ClothGpu), when the GPU has
    // one: a compute-only family, or a second queue of the graphics family.
    std::optional<uint32_t> compute;
    uint32_t computeIndex = 0;

    // True when graphics and present are both there.
    bool isComplete() const { return graphics.has_value() && present.has_value(); }
    // The graphics and present families. A device is only made on a GPU
    // with both (isComplete), so these throw only if asked before that.
    uint32_t graphicsFamily() const { return required(graphics); }
    uint32_t presentFamily() const { return required(present); }
    static uint32_t required(const std::optional<uint32_t>& family) {
        if (!family) throw std::logic_error("a queue family the device was not made with");
        return *family;
    }
};

// Wraps VkInstance + VkPhysicalDevice + VkDevice + VMA allocator.
// One "lego piece": everything the rest of the renderer needs to talk to the GPU.
class VulkanDevice {
public:
    VulkanDevice(Window& window, bool enableValidation);
    ~VulkanDevice();

    VulkanDevice(const VulkanDevice&) = delete;
    VulkanDevice& operator=(const VulkanDevice&) = delete;

    // The Vulkan version the instance is created for (VkApplicationInfo::apiVersion).
    // Libraries that load their own function pointers ask for it (ImGui's backend).
    static constexpr uint32_t kApiVersion = VK_API_VERSION_1_2;

    // The Vulkan instance.
    VkInstance instance() const { return m_instance; }
    // The GPU.
    VkPhysicalDevice physicalDevice() const { return m_physicalDevice; }
    // The logical device.
    VkDevice device() const { return m_device; }
    // The window's surface.
    VkSurfaceKHR surface() const { return m_surface; }
    // The memory allocator.
    VmaAllocator allocator() const { return m_allocator; }
    // Runs `destroy` once the frames that may still use the object have finished (kDeferFrames sweeps, one per
    // rendered frame), instead of at once: for an image view or image dropped while a frame may still draw with it
    // (G51 hardening, [theory] until the PC run shows the validation errors gone). Safe from any thread.
    void deferDestroy(std::function<void()> destroy);
    // The same for a whole object (a buffer that is being replaced by a bigger one): it is kept alive until the frames
    // that may still use it, including the one being recorded now, have finished. Waiting for the device to be idle does
    // not cover the command buffer still being recorded: the validation layer reported "vkDestroyBuffer ... in use by
    // VkCommandBuffer" ten times at the first screenshots of a Chaos Buddies film (b62).
    template <class T>
    void retire(std::unique_ptr<T> object) {
        if (!object) return;
        deferDestroy([keep = std::shared_ptr<T>(std::move(object))]() mutable { keep.reset(); });
    }
    // Called once per frame after its fence wait: runs what has waited long enough.
    void sweepDeferred();
    // Runs every deferred destroy now, whatever its age. Only after waiting for the device to be idle: an extra
    // window's old swapchains (G640) must go before its surface does.
    void flushDeferred();
    // How many objects wait on the deferred list (tests).
    size_t deferredCount() const;
    // How many sweeps an object waits before it is destroyed.
    static constexpr uint64_t deferFrames() { return kDeferFrames; }

    // The graphics queue.
    VkQueue graphicsQueue() const { return m_graphicsQueue; }
    // The present queue.
    VkQueue presentQueue() const { return m_presentQueue; }
    // The queue of its own for compute (null when the GPU has only the
    // graphics queue): work there runs beside the frame's, not after it.
    VkQueue computeQueue() const { return m_computeQueue; }
    const QueueFamilyIndices& queueFamilies() const { return m_queueFamilies; }

    // The pool command buffers come from.
    VkCommandPool commandPool() const { return m_commandPool; }
    // Uploads that never stall the CPU (task 217b, khy/UploadQueue.h):
    // Buffer::createDeviceLocal and texture uploads go through it.
    UploadQueue& uploads() { return *m_uploads; }

    // Finds a memory type that matches the filter and properties.
    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const;

    // Nanoseconds per timestamp tick on this device — needed to convert
    // vkCmdWriteTimestamp results into real time for GPU profiling.
    double timestampPeriodNs() const { return m_timestampPeriodNs; }
    bool largePointsSupported() const { return m_largePointsSupported; }
    // BC7 textures (KTX2 from khy_texcook) can be sampled as they are;
    // without it khy::Texture decodes them to RGBA8 on load.
    bool bc7Supported() const { return m_bc7Supported; }
    bool astcSupported() const { return m_astcSupported; } // ASTC 4x4 and 6x6 LDR sampled as they are (ENG-F60)
    // 1.0 when samplerAnisotropy isn't supported (and so not enabled).
    float maxSamplerAnisotropy() const { return m_maxSamplerAnisotropy; }
    // Highest MSAA count both a colour and a depth attachment support.
    VkSampleCountFlagBits maxUsableSampleCount() const { return m_maxSampleCount; }
    // A CPU rasteriser (lavapipe/llvmpipe, the min-spec reference).
    bool isSoftwareRasterizer() const { return m_softwareRasterizer; }
    // Inline ray tracing (ENG-F02): VK_KHR_ray_query with acceleration
    // structures, buffer device addresses and descriptor indexing, enabled
    // when the device has them all (RADV, lavapipe, NVIDIA, Intel Arc).
    // KHY_RAY_QUERY=0 leaves them off, to test the fallback.
    bool rayQuery() const { return m_rayQuery; }
    // Buffer device addresses (VK 1.2 bufferDeviceAddress) are on: buffers
    // made with VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT have an address.
    bool bufferAddresses() const { return m_bufferAddresses; }
    // A portability driver: MoltenVK on macOS and iOS (P3, docs/MACOS.md).
    bool portabilitySubset() const { return m_portabilitySubset; }
    // Software ray tracing (ENG-F86) from the start: khy::RayScene builds
    // BVHs on the CPU and sun shadow rays are a compute shader, because the
    // device has no ray query (or KHY_SOFTWARE_RAYS=1 asked for it anyway).
    // Application::setShadowRays can switch to it later too.
    bool softwareRays() const { return m_softwareRays; }
    // Indirect draws may start at any instance (GPU culling needs it).
    bool drawIndirectFirstInstance() const { return m_drawIndirectFirstInstance; }
    // Several indirect draws in one call (big crowds: every body's people at one level of detail).
    bool multiDrawIndirect() const { return m_multiDrawIndirect; }
    // Fragment shaders may write storage buffers (texture streaming's feedback, ENG-F61).
    bool fragmentStores() const { return m_fragmentStores; }
    // Variable-rate shading (ENG-F06, khy/ShadingRate.h): the 3D pass has a
    // shading-rate image with one texel per shadingRateTexel() pixels, and
    // every graphics pipeline takes its rate from that image. False when the
    // GPU lacks it or KHY_VRS=0.
    bool shadingRateImage() const { return m_shadingRate; }
    VkExtent2D shadingRateTexel() const { return m_shadingRateTexel; }
    // Sample count of the attachments in a render pass, so khy::Pipeline
    // can match it without every caller passing it along. Passes never
    // registered are single-sampled (shadow, UI, offscreen passes).
    void setRenderPassSamples(VkRenderPass pass, VkSampleCountFlagBits samples) { m_passSamples[pass] = samples; }
    VkSampleCountFlagBits renderPassSamples(VkRenderPass pass) const {
        auto it = m_passSamples.find(pass);
        return it == m_passSamples.end() ? VK_SAMPLE_COUNT_1_BIT : it->second;
    }

    // True only if KHY_ENABLE_GPU_PROFILER was set at build time AND the
    // VulkanProfiler layer was actually found installed at instance
    // creation — see docs/HISTORY.md "GPU profiler (VulkanProfiler) integration".
    // Code that wants to call vkGetProfilerFrameDataEXT (StatsModule,
    // once that slice lands) should check this first rather than assume
    // the layer is present just because the build option was on.
    bool gpuProfilerEnabled() const { return m_gpuProfilerEnabled; }
    // Task 124. Whether the validation layer runs (KHY_ENABLE_VALIDATION or
    // KHY_GPU_AV, and the layer is installed), and whether it also checks
    // every shader's buffer and descriptor indices on the GPU (KHY_GPU_AV=1).
    bool validationEnabled() const { return m_validationEnabled; }
    bool gpuAssistedValidation() const { return m_gpuAssistedValidation; }
    static bool gpuAssistedValidationRequested();
    // Validation errors reported since the program started, on any device.
    static uint64_t validationErrors();

    // What StatsModule actually pulls out of the layer's frame-data tree
    // each frame: total frame duration as the layer measured it (an
    // independent cross-check against this engine's own timestamp-query
    // GPU timing in Renderer), and a real count of leaf commands
    // (VK_PROFILER_REGION_TYPE_COMMAND_EXT nodes — actual draws/
    // dispatches/copies, not render passes or pipelines) recursively
    // walked from the returned tree. valid is false if the profiler
    // isn't enabled or the query failed — always check it.
    struct GpuProfilerFrameSummary {
        bool valid = false;
        float frameDurationMs = 0.0f;
        uint32_t commandCount = 0;
    };
    // A summary of what the GPU did in a frame.
    GpuProfilerFrameSummary queryGpuProfilerFrameSummary() const;

private:
    void createInstance(bool enableValidation);
    void setupDebugMessenger();
    void pickPhysicalDevice();
    void createLogicalDevice();
    void createAllocator();
    void createCommandPool();
    void loadGpuProfilerFunctions(); // no-op if m_gpuProfilerEnabled is false

    template <class Has>
    bool detectShadingRate(const Has& has);
    QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device) const;
    bool isDeviceSuitable(VkPhysicalDevice device) const;

    Window& m_window;

    VkInstance m_instance = VK_NULL_HANDLE;
    VkDebugUtilsMessengerEXT m_debugMessenger = VK_NULL_HANDLE;
    VkSurfaceKHR m_surface = VK_NULL_HANDLE;
    VkPhysicalDevice m_physicalDevice = VK_NULL_HANDLE;
    VkDevice m_device = VK_NULL_HANDLE;
    VmaAllocator m_allocator = VK_NULL_HANDLE;

    VkQueue m_graphicsQueue = VK_NULL_HANDLE;
    VkQueue m_presentQueue = VK_NULL_HANDLE;
    VkQueue m_computeQueue = VK_NULL_HANDLE;
    QueueFamilyIndices m_queueFamilies;

    VkCommandPool m_commandPool = VK_NULL_HANDLE;
    std::unique_ptr<UploadQueue> m_uploads;
    struct Deferred { uint64_t frame; std::function<void()> destroy; };
    mutable std::mutex m_deferMutex;
    std::vector<Deferred> m_deferred;
    uint64_t m_deferFrame = 0;
    static constexpr uint64_t kDeferFrames = 4; // frames in flight (2) plus a margin

    double m_timestampPeriodNs = 1.0;
    bool m_largePointsSupported = false;
    bool m_bc7Supported = false;
    bool m_astcSupported = false;
    float m_maxSamplerAnisotropy = 1.0f;
    VkSampleCountFlagBits m_maxSampleCount = VK_SAMPLE_COUNT_1_BIT;
    bool m_softwareRasterizer = false;
    bool m_rayQuery = false;
    bool m_bufferAddresses = false;
    bool m_portabilitySubset = false;
    bool m_softwareRays = false;
    bool m_drawIndirectFirstInstance = false;
    bool m_multiDrawIndirect = false;
    bool m_fragmentStores = false;
    std::unordered_map<VkRenderPass, VkSampleCountFlagBits> m_passSamples;

    bool m_validationEnabled = false;
    bool m_gpuAssistedValidation = false;
    bool m_gpuProfilerEnabled = false;

#if KHY_ENABLE_GPU_PROFILER
    // Loaded via vkGetDeviceProcAddr, not volk — these are a third-party
    // layer's extension functions, not core Vulkan or something volk's
    // generated loader knows about. Null unless m_gpuProfilerEnabled.
    PFN_vkGetProfilerFrameDataEXT m_vkGetProfilerFrameDataEXT = nullptr;
    PFN_vkFreeProfilerFrameDataEXT m_vkFreeProfilerFrameDataEXT = nullptr;
#endif
    // Features the device is created with beyond VkPhysicalDeviceFeatures (FP16 and subgroup sizes for FSR 2).
    VkPhysicalDeviceVulkan11Features m_v11{};
    VkPhysicalDeviceSubgroupSizeControlFeaturesEXT m_sizeControl{};
    bool m_featureChain = false;
    VkPhysicalDeviceFragmentShadingRateFeaturesKHR m_shadingRateFeatures{};
    bool m_shadingRate = false;
    VkExtent2D m_shadingRateTexel{ 0, 0 };
};

} // namespace khy
