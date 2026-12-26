#include "VulkanDevice.h"
#include "VulkanSurface.h"
#include "khy/DevTools.h"
#include "khy/Window.h"
#include "VulkanCheck.h"
#include "khy/Log.h"
#include "PipelineCache.h"
#include "UploadQueue.h"

#if KHY_ENABLE_GPU_PROFILER
#include <VkProfilerEXT.h>
#endif
// VK_KHR_portability_subset (MoltenVK) is still a provisional extension: its
// features struct lives in the beta header, which vulkan.h leaves out.
#include <vulkan/vulkan_beta.h>

#include <atomic>
#include <cstdlib>
#include <string>
#include <cstring>
#include <iostream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <vector>
#include <algorithm>
#if defined(__linux__) && defined(__GLIBC__)
#include <execinfo.h>
#endif
#include <cstdlib>
#ifdef __linux__
#include <dlfcn.h>
#endif
#include <atomic>

namespace khy {

namespace {

// A GPU driver (Mesa's RADV, for one) can crash inside vkCreateSwapchainKHR or the first present on an X server that cannot
// share GPU buffers: Xvfb and other virtual displays lack the DRI3 extension. This asks the X server. True only when there is
// an X display (no Wayland) that answers and has no DRI3; any doubt is false. KHY_PRESENT_CHECK=0 skips it.
bool xServerLacksDri3() {
#ifdef __linux__
    if (const char* mode = std::getenv("KHY_PRESENT_CHECK")) {
        if (std::strcmp(mode, "0") == 0) return false;
        if (std::strcmp(mode, "pretend") == 0) return true; // tests: act as if the X server had no DRI3
    }
    if (!std::getenv("DISPLAY") || std::getenv("WAYLAND_DISPLAY")) return false;
    void* lib = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
    if (!lib) return false;
    struct Display;
    using Open = Display* (*)(const char*);
    using Query = int (*)(Display*, const char*, int*, int*, int*);
    using Close = int (*)(Display*);
    const auto open = reinterpret_cast<Open>(dlsym(lib, "XOpenDisplay"));
    const auto query = reinterpret_cast<Query>(dlsym(lib, "XQueryExtension"));
    const auto close = reinterpret_cast<Close>(dlsym(lib, "XCloseDisplay"));
    bool lacks = false;
    if (open && query && close) {
        if (Display* d = open(nullptr)) {
            int op = 0, ev = 0, er = 0;
            lacks = !query(d, "DRI3", &op, &ev, &er);
            close(d);
        }
    }
    dlclose(lib);
    return lacks;
#else
    return false;
#endif
}

const std::vector<const char*> kValidationLayers = {
    "VK_LAYER_KHRONOS_validation"
};

// lstalmir/VulkanProfiler — see docs/HISTORY.md "GPU profiler (VulkanProfiler)
// integration" for the full story: what this layer actually is, how it
// was verified, and what's still not done. Not built/installed by this
// repo — it's a separate system-level Vulkan layer, same as the
// validation layer above. This constant, the availability check, and
// the enable logic below all work correctly whether or not it's
// actually installed, exactly like validation layers already do.
#if KHY_ENABLE_GPU_PROFILER
const char* kGpuProfilerLayerName = "VK_LAYER_PROFILER_unified";
#endif

const std::vector<const char*> kDeviceExtensions = {
    VK_KHR_SWAPCHAIN_EXTENSION_NAME
};

bool hasExtension(const std::vector<VkExtensionProperties>& available, const char* name) {
    return std::any_of(available.begin(), available.end(), [&](const VkExtensionProperties& e) { return std::strcmp(e.extensionName, name) == 0; });
}

// What a portability driver (MoltenVK) leaves out of full Vulkan, by name,
// for the log: the engine uses none of these today, so a new use shows up
// here first when a Mac misdraws.
std::string portabilityGaps(VkPhysicalDevice device) {
    VkPhysicalDevicePortabilitySubsetFeaturesKHR p{};
    // Its sType is declared only with VK_ENABLE_BETA_EXTENSIONS, which would
    // have to come before volk; the value is fixed by the registry.
    p.sType = static_cast<VkStructureType>(1000163000); // VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PORTABILITY_SUBSET_FEATURES_KHR
    VkPhysicalDeviceFeatures2 f{};
    f.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    f.pNext = &p;
    vkGetPhysicalDeviceFeatures2(device, &f);
    const std::pair<VkBool32, const char*> features[] = {
        { p.constantAlphaColorBlendFactors, "constantAlphaColorBlendFactors" },
        { p.events, "events" },
        { p.imageViewFormatReinterpretation, "imageViewFormatReinterpretation" },
        { p.imageViewFormatSwizzle, "imageViewFormatSwizzle" },
        { p.imageView2DOn3DImage, "imageView2DOn3DImage" },
        { p.multisampleArrayImage, "multisampleArrayImage" },
        { p.mutableComparisonSamplers, "mutableComparisonSamplers" },
        { p.pointPolygons, "pointPolygons" },
        { p.samplerMipLodBias, "samplerMipLodBias" },
        { p.separateStencilMaskRef, "separateStencilMaskRef" },
        { p.shaderSampleRateInterpolationFunctions, "shaderSampleRateInterpolationFunctions" },
        { p.tessellationIsolines, "tessellationIsolines" },
        { p.tessellationPointMode, "tessellationPointMode" },
        { p.triangleFans, "triangleFans" },
        { p.vertexAttributeAccessBeyondStride, "vertexAttributeAccessBeyondStride" },
    };
    std::string out;
    for (const auto& [on, name] : features) {
        if (on) continue;
        if (!out.empty()) out += ", ";
        out += name;
    }
    return out.empty() ? "nothing" : out;
}

bool isInstanceLayerAvailable(const char* layerName) {
    uint32_t layerCount = 0;
    vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
    std::vector<VkLayerProperties> availableLayers(layerCount);
    vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data());

    for (const auto& props : availableLayers) {
        if (std::strcmp(layerName, props.layerName) == 0) return true;
    }
    return false;
}

bool checkValidationLayerSupport() {
    for (const char* layerName : kValidationLayers) {
        if (!isInstanceLayerAvailable(layerName)) return false;
    }
    return true;
}

// Validation errors since the program started (task 124): the GPU-assisted
// run of every demo (tools/ci/gpu_av_demos.sh) and the tests read it.
std::atomic<uint64_t> g_validationErrors{0};

VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT /*type*/,
    const VkDebugUtilsMessengerCallbackDataEXT* data,
    void* /*userData*/) {
    if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) {
        const uint64_t n = g_validationErrors.fetch_add(1, std::memory_order_relaxed);
        log::get("VulkanDevice")->error("{}", data->pMessage);
#if defined(__linux__) && defined(__GLIBC__)
        // The first few errors say where the call came from (the layer calls this on the thread that made the bad call): a
        // "vkDestroyBuffer ... in use" names no owner otherwise. Feed the module+offset lines to addr2line -e <module> -f -C.
        if (n < 4) {
            void* frames[24];
            const int count = backtrace(frames, 24);
            if (char** lines = backtrace_symbols(frames, count)) {
                std::string trace;
                for (int i = 1; i < count; ++i) trace += std::string("\n    ") + lines[i];
                std::free(lines);
                log::get("VulkanDevice")->error("the call came from:{}", trace);
            }
        }
#else
        (void)n;
#endif
    } else if (severity >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT) {
        log::get("VulkanDevice")->warn("{}", data->pMessage);
    }
    return VK_FALSE;
}

VulkanDeviceNeeds& needsStore() {
    static VulkanDeviceNeeds needs;
    return needs;
}

// Adds each wanted name the driver has and the list lacks; logs the rest.
void addWanted(std::vector<const char*>& list, const std::vector<std::string>& wanted,
               const std::vector<std::string>& available, const char* what) {
    for (const std::string& name : wanted) {
        if (std::find(available.begin(), available.end(), name) == available.end()) {
            log::get("VulkanDevice")->warn("the headset wants {} extension {}, which this driver lacks", what, name);
            continue;
        }
        if (std::none_of(list.begin(), list.end(), [&](const char* n) { return name == n; })) list.push_back(name.c_str());
    }
}

} // namespace

void setVulkanDeviceNeeds(VulkanDeviceNeeds needs) { needsStore() = std::move(needs); }
const VulkanDeviceNeeds& vulkanDeviceNeeds() { return needsStore(); }

std::vector<const char*> surfaceMaintenanceExtensions(const std::vector<std::string>& available, const std::vector<const char*>& enabled) {
    const auto isEnabled = [&](const char* name) { return std::any_of(enabled.begin(), enabled.end(), [&](const char* e) { return std::strcmp(e, name) == 0; }); };
    const auto isAvailable = [&](const char* name) { return std::find(available.begin(), available.end(), name) != available.end(); };
    static const char* const kSet[] = {VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME, VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME};
    std::vector<const char*> add;
    if (!isEnabled(VK_KHR_SURFACE_EXTENSION_NAME)) return add;
    for (const char* name : kSet) {
        if (!isAvailable(name)) return {};
        if (!isEnabled(name)) add.push_back(name);
    }
    return add;
}

OptionalLayerResult createInstanceWithOptionalLayer(const VkInstanceCreateInfo& info, const char* layer, const char* layerExtension,
                                                    const void* retryNext, VkInstance* out) {
    OptionalLayerResult r;
    r.withLayer = vkCreateInstance(&info, nullptr, out);
    r.result = r.withLayer;
    if (r.withLayer == VK_SUCCESS) return r;
    const auto named = [](const char* name) { return [name](const char* e) { return name && std::strcmp(e, name) == 0; }; };
    std::vector<const char*> layers(info.ppEnabledLayerNames, info.ppEnabledLayerNames + info.enabledLayerCount);
    const auto layerEnd = std::remove_if(layers.begin(), layers.end(), named(layer));
    if (layerEnd == layers.end()) return r; // it wasn't asked for: the failure is someone else's
    layers.erase(layerEnd, layers.end());
    std::vector<const char*> extensions(info.ppEnabledExtensionNames, info.ppEnabledExtensionNames + info.enabledExtensionCount);
    extensions.erase(std::remove_if(extensions.begin(), extensions.end(), named(layerExtension)), extensions.end());
    VkInstanceCreateInfo retry = info;
    retry.pNext = retryNext;
    retry.enabledLayerCount = static_cast<uint32_t>(layers.size());
    retry.ppEnabledLayerNames = layers.empty() ? nullptr : layers.data();
    retry.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    retry.ppEnabledExtensionNames = extensions.empty() ? nullptr : extensions.data();
    *out = VK_NULL_HANDLE;
    r.result = vkCreateInstance(&retry, nullptr, out);
    r.dropped = true;
    return r;
}

bool noteSkippedLayer(const char* layer, VkResult withLayer) {
    static std::atomic<bool> noted{ false };
    if (noted.exchange(true)) return false;
    log::get("VulkanDevice")->info("optional layer '{}' is installed but does not load on this machine (vkCreateInstance: VkResult {}); "
                                   "running without it. Reinstall or unregister the layer to make this line go away.",
                                   layer ? layer : "?", static_cast<int>(withLayer));
    return true;
}

uint64_t VulkanDevice::validationErrors() { return g_validationErrors.load(std::memory_order_relaxed); }

bool VulkanDevice::gpuAssistedValidationRequested() {
    const char* v = dev::env("KHY_GPU_AV");
    return v && *v && std::strcmp(v, "0") != 0;
}

VulkanDevice::VulkanDevice(Window& window, bool enableValidation)
    : m_window(window), m_validationEnabled(enableValidation) {
    // KHY_GPU_AV=1 (task 124): the validation layer also checks, on the GPU,
    // every buffer and descriptor index the shaders use. Several times
    // slower; for test runs only (tools/ci/gpu_av_demos.sh).
    if (gpuAssistedValidationRequested()) {
        enableValidation = true;
        m_validationEnabled = true;
    }
    // The library the window loaded (MoltenVK in a Mac bundle, KHY_VULKAN_LIBRARY), else the system's loader.
    for (const std::string& note : window.vulkanLibraryNotes()) log::get("VulkanDevice")->warn("{}", note);
    if (!window.vulkanLibrary().empty()) {
        log::get("VulkanDevice")->info("Vulkan from {}", window.vulkanLibrary());
        const PFN_vkGetInstanceProcAddr getInstanceProcAddr = vk::getInstanceProcAddr();
        if (!getInstanceProcAddr) throw std::runtime_error("no vkGetInstanceProcAddr in " + window.vulkanLibrary());
        volkInitializeCustom(getInstanceProcAddr);
    } else {
        VK_CHECK(volkInitialize());
    }

    createInstance(enableValidation);
    volkLoadInstance(m_instance);

    if (enableValidation) {
        setupDebugMessenger();
    }

    m_surface = vk::createSurface(m_window, m_instance);

    pickPhysicalDevice();
    createLogicalDevice();
    volkLoadDevice(m_device);

    createAllocator();
    createCommandPool();
    m_uploads = std::make_unique<UploadQueue>(*this);
    loadGpuProfilerFunctions();
    pipelinecache::open(m_physicalDevice, m_device);
}

void VulkanDevice::deferDestroy(std::function<void()> destroy) {
    std::lock_guard<std::mutex> lock(m_deferMutex);
    m_deferred.push_back({ m_deferFrame, std::move(destroy) });
}

size_t VulkanDevice::deferredCount() const {
    std::lock_guard<std::mutex> lock(m_deferMutex);
    return m_deferred.size();
}

void VulkanDevice::sweepDeferred() {
    std::vector<Deferred> due;
    {
        std::lock_guard<std::mutex> lock(m_deferMutex);
        ++m_deferFrame;
        auto split = std::stable_partition(m_deferred.begin(), m_deferred.end(),
                                           [&](const Deferred& d) { return m_deferFrame - d.frame < kDeferFrames; });
        due.assign(std::make_move_iterator(split), std::make_move_iterator(m_deferred.end()));
        m_deferred.erase(split, m_deferred.end());
    }
    for (Deferred& d : due) d.destroy();
}

void VulkanDevice::flushDeferred() {
    for (;;) { // what goes may hold buffers of its own, which join the list as it is destroyed
        std::vector<Deferred> rest;
        {
            std::lock_guard<std::mutex> lock(m_deferMutex);
            rest.swap(m_deferred);
        }
        if (rest.empty()) return;
        for (Deferred& d : rest) {
            d.destroy();
            d.destroy = nullptr; // and what it kept alive with it
        }
    }
}

VulkanDevice::~VulkanDevice() {
    // One line the GPU-assisted run (tools/ci/gpu_av_demos.sh) looks for.
    if (m_validationEnabled)
        log::get("VulkanDevice")->info("validation summary: {} error(s), GPU-assisted {}", validationErrors(),
                                       m_gpuAssistedValidation ? "on" : "off");
    if (m_device) vkDeviceWaitIdle(m_device);
    flushDeferred(); // the allocator is still there
    m_uploads.reset(); // waits for its last uploads, frees their staging buffers while the allocator is still there
    if (m_device) pipelinecache::close(m_device);
    if (m_commandPool) vkDestroyCommandPool(m_device, m_commandPool, nullptr);
    if (m_allocator) vmaDestroyAllocator(m_allocator);
    if (m_device) vkDestroyDevice(m_device, nullptr);
    if (m_debugMessenger) vkDestroyDebugUtilsMessengerEXT(m_instance, m_debugMessenger, nullptr);
    if (m_surface) vkDestroySurfaceKHR(m_instance, m_surface, nullptr);
    if (m_instance) vkDestroyInstance(m_instance, nullptr);
}

void VulkanDevice::createInstance(bool enableValidation) {
    if (enableValidation && !checkValidationLayerSupport()) {
        log::get("VulkanDevice")->warn("validation layers requested but not available; continuing without them");
        enableValidation = false;
        m_validationEnabled = false;
    }

    std::vector<const char*> layers;
    if (enableValidation) {
        layers.insert(layers.end(), kValidationLayers.begin(), kValidationLayers.end());
    }

#if KHY_ENABLE_GPU_PROFILER
    // See the comment on kGpuProfilerLayerName: this degrades gracefully
    // to "not enabled, logged, nothing else changes" if the layer isn't
    // actually installed on this machine — same pattern as validation
    // layers just above.
    m_gpuProfilerEnabled = isInstanceLayerAvailable(kGpuProfilerLayerName);
    if (m_gpuProfilerEnabled) {
        layers.push_back(kGpuProfilerLayerName);
        // "enabled" is logged once the instance is made with it (below): a
        // layer can be listed and still fail to load.
    } else {
        log::get("VulkanDevice")->warn(
            "KHY_ENABLE_GPU_PROFILER is on but layer '{}' isn't installed — see docs/HISTORY.md "
            "'GPU profiler (VulkanProfiler) integration' for how to build/install it. Continuing without it.",
            kGpuProfilerLayerName);
    }
#endif

    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "3dco-engine";
    appInfo.applicationVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.pEngineName = "3dco-engine";
    appInfo.engineVersion = VK_MAKE_VERSION(0, 1, 0);
    appInfo.apiVersion = kApiVersion;

    auto extensions = vk::instanceExtensions();
    if (enableValidation) {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }
    // KHY_GPU_AV: VkValidationFeaturesEXT below; the layer itself offers its extension.
    m_gpuAssistedValidation = enableValidation && gpuAssistedValidationRequested();
    if (m_gpuAssistedValidation) {
        uint32_t count = 0;
        vkEnumerateInstanceExtensionProperties(kValidationLayers[0], &count, nullptr);
        std::vector<VkExtensionProperties> fromLayer(count);
        vkEnumerateInstanceExtensionProperties(kValidationLayers[0], &count, fromLayer.data());
        if (hasExtension(fromLayer, VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME)) extensions.push_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
    }
    if (!vulkanDeviceNeeds().instanceExtensions.empty()) {
        uint32_t count = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> props(count);
        vkEnumerateInstanceExtensionProperties(nullptr, &count, props.data());
        std::vector<std::string> available;
        available.reserve(props.size());
        for (const VkExtensionProperties& p : props) available.emplace_back(p.extensionName);
        addWanted(extensions, vulkanDeviceNeeds().instanceExtensions, available, "instance");
    }

    // An implicit layer may force VK_EXT_swapchain_maintenance1 on the device
    // (Gamescope WSI does); give it the instance extension it needs.
    {
        uint32_t count = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> props(count);
        vkEnumerateInstanceExtensionProperties(nullptr, &count, props.data());
        std::vector<std::string> available;
        available.reserve(props.size());
        for (const VkExtensionProperties& p : props) available.emplace_back(p.extensionName);
        for (const char* name : surfaceMaintenanceExtensions(available, extensions)) extensions.push_back(name);
    }

#if KHY_ENABLE_GPU_PROFILER
    // Requests VK_PROFILER_MODE_PER_DRAWCALL_EXT — the finest-grained
    // sampling mode the layer supports, matching "check everything up to
    // the draw calls." Only meaningful if m_gpuProfilerEnabled is true;
    // harmless (ignored) otherwise since no layer is present to read it.
    //
    // VK_EXT_layer_settings must actually be in the enabled extension
    // list for this pNext chain to be valid — a real bug, not just
    // theoretical: found after a real user on real AMD hardware (RX
    // 9070XT) hit vkCreateInstance failing with VK_ERROR_LAYER_NOT_
    // PRESENT (-6), which this sandbox's lavapipe software renderer
    // apparently tolerated without the extension enabled but a real
    // driver's stricter validation did not.
    if (m_gpuProfilerEnabled) {
        extensions.push_back(VK_EXT_LAYER_SETTINGS_EXTENSION_NAME);
    }

    VkLayerSettingEXT profilerSetting{};
    profilerSetting.pLayerName = kGpuProfilerLayerName;
    profilerSetting.pSettingName = "sampling_mode";
    profilerSetting.type = VK_LAYER_SETTING_TYPE_STRING_EXT;
    profilerSetting.valueCount = 1;
    static const char* kDrawcallMode = "drawcall";
    profilerSetting.pValues = &kDrawcallMode;

    VkLayerSettingsCreateInfoEXT layerSettingsInfo{};
    layerSettingsInfo.sType = VK_STRUCTURE_TYPE_LAYER_SETTINGS_CREATE_INFO_EXT;
    layerSettingsInfo.settingCount = 1;
    layerSettingsInfo.pSettings = &profilerSetting;
#endif

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    // Portability drivers (MoltenVK on macOS and iOS: Vulkan on Metal) are
    // only listed to an instance that asks for them (P3, docs/MACOS.md);
    // without this a Mac with the Vulkan SDK has no device at all.
    {
        uint32_t count = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> available(count);
        vkEnumerateInstanceExtensionProperties(nullptr, &count, available.data());
        if (hasExtension(available, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME)) {
            if (std::none_of(extensions.begin(), extensions.end(), [](const char* e) { return std::strcmp(e, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME) == 0; }))
                extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
            createInfo.flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
        }
    }
    createInfo.pApplicationInfo = &appInfo;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();
    createInfo.enabledLayerCount = static_cast<uint32_t>(layers.size());
    createInfo.ppEnabledLayerNames = layers.empty() ? nullptr : layers.data();

#if KHY_ENABLE_GPU_PROFILER
    if (m_gpuProfilerEnabled) {
        createInfo.pNext = &layerSettingsInfo;
    }
#endif

    // GPU-assisted validation (KHY_GPU_AV, task 124): the layer adds bounds
    // checks to every shader and reports an index outside a buffer or a
    // descriptor array with the shader and line. VkValidationFeaturesEXT
    // (VK_EXT_validation_features, provided by the layer) works on every
    // layer version we meet; the layer turns on the device features it
    // needs. Khronos: "GPU-Assisted Validation", docs/gpu_validation.md in
    // KhronosGroup/Vulkan-ValidationLayers.
    const VkValidationFeatureEnableEXT gpuAvFeatures[] = { VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_EXT,
                                                           VK_VALIDATION_FEATURE_ENABLE_GPU_ASSISTED_RESERVE_BINDING_SLOT_EXT };
    VkValidationFeaturesEXT validationFeatures{};
    validationFeatures.sType = VK_STRUCTURE_TYPE_VALIDATION_FEATURES_EXT;
    validationFeatures.enabledValidationFeatureCount = static_cast<uint32_t>(std::size(gpuAvFeatures));
    validationFeatures.pEnabledValidationFeatures = gpuAvFeatures;
    // The same features with nothing after them: the chain for a retry without the profiler layer
    // (its layer settings must not be passed once VK_EXT_layer_settings is dropped).
    VkValidationFeaturesEXT retryFeatures = validationFeatures;
    if (m_gpuAssistedValidation) {
        validationFeatures.pNext = createInfo.pNext;
        createInfo.pNext = &validationFeatures;
        log::get("VulkanDevice")->info("GPU-assisted validation on (KHY_GPU_AV): every shader's buffer and descriptor indices are checked");
    } else if (gpuAssistedValidationRequested()) {
        log::get("VulkanDevice")->error("KHY_GPU_AV is set but the validation layer is not installed: nothing is checked");
    }
    (void)retryFeatures;

#if KHY_ENABLE_GPU_PROFILER

    VkResult result = VK_SUCCESS;
    if (m_gpuProfilerEnabled) {
        // Graceful fallback, not just a graceful enumeration check: the
        // layer's manifest can be registered (so isInstanceLayerAvailable
        // finds it) while the loader can't load or start it. Seen on a real
        // RX 9070 XT: vkCreateInstance failed with VK_ERROR_LAYER_NOT_PRESENT
        // (-6). The instance is made again without the layer, its settings
        // and VK_EXT_layer_settings (task 149: an info line, not a warning).
        const OptionalLayerResult made = createInstanceWithOptionalLayer(createInfo, kGpuProfilerLayerName,
                                                                         VK_EXT_LAYER_SETTINGS_EXTENSION_NAME,
                                                                         m_gpuAssistedValidation ? &retryFeatures : nullptr, &m_instance);
        result = made.result;
        if (made.dropped) {
            m_gpuProfilerEnabled = false;
            noteSkippedLayer(kGpuProfilerLayerName, made.withLayer);
        } else if (result == VK_SUCCESS) {
            log::get("VulkanDevice")->info("GPU profiler layer '{}' found and enabled", kGpuProfilerLayerName);
        }
    } else {
        result = vkCreateInstance(&createInfo, nullptr, &m_instance);
    }
#else
    const VkResult result = vkCreateInstance(&createInfo, nullptr, &m_instance);
#endif

    VK_CHECK(result);
}

void VulkanDevice::setupDebugMessenger() {
    VkDebugUtilsMessengerCreateInfoEXT createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT;
    createInfo.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT |
                                  VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
                                  VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
    createInfo.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
                              VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                              VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
    createInfo.pfnUserCallback = debugCallback;

    if (vkCreateDebugUtilsMessengerEXT) {
        VK_CHECK(vkCreateDebugUtilsMessengerEXT(m_instance, &createInfo, nullptr, &m_debugMessenger));
    }
}

QueueFamilyIndices VulkanDevice::findQueueFamilies(VkPhysicalDevice device) const {
    QueueFamilyIndices indices;

    uint32_t count = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
    std::vector<VkQueueFamilyProperties> families(count);
    vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());

    for (uint32_t i = 0; i < count; ++i) {
        if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            indices.graphics = i;
        }

        VkBool32 presentSupport = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(device, i, m_surface, &presentSupport);
        if (presentSupport) {
            indices.present = i;
        }

        if (indices.isComplete()) break;
    }
    // Compute beside the frame: a compute-only family (AMD, NVIDIA), else a
    // second queue of the graphics family (NVIDIA has 16).
    for (uint32_t i = 0; i < count; ++i) {
        if ((families[i].queueFlags & VK_QUEUE_COMPUTE_BIT) && !(families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && families[i].queueCount > 0) {
            indices.compute = i;
            indices.computeIndex = 0;
            break;
        }
    }
    if (!indices.compute && indices.graphics && families[*indices.graphics].queueCount > 1) {
        indices.compute = indices.graphics;
        indices.computeIndex = 1;
    }

    return indices;
}

bool VulkanDevice::isDeviceSuitable(VkPhysicalDevice device) const {
    QueueFamilyIndices indices = findQueueFamilies(device);
    if (!indices.isComplete()) return false;

    uint32_t extensionCount = 0;
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, nullptr);
    std::vector<VkExtensionProperties> available(extensionCount);
    vkEnumerateDeviceExtensionProperties(device, nullptr, &extensionCount, available.data());

    std::set<std::string> required(kDeviceExtensions.begin(), kDeviceExtensions.end());
    for (const auto& ext : available) {
        required.erase(ext.extensionName);
    }
    if (!required.empty()) return false;

    uint32_t formatCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(device, m_surface, &formatCount, nullptr);
    uint32_t presentModeCount = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(device, m_surface, &presentModeCount, nullptr);

    return formatCount > 0 && presentModeCount > 0;
}

void VulkanDevice::pickPhysicalDevice() {
    uint32_t count = 0;
    vkEnumeratePhysicalDevices(m_instance, &count, nullptr);
    if (count == 0) {
        throw std::runtime_error("no GPUs with Vulkan support found");
    }
    std::vector<VkPhysicalDevice> devices(count);
    vkEnumeratePhysicalDevices(m_instance, &count, devices.data());

    // A headset's runtime names the GPU it draws on: that one, when it can show the window too.
    if (vulkanDeviceNeeds().physicalDevice) {
        const auto wanted = vulkanDeviceNeeds().physicalDevice(m_instance);
        if (wanted != VK_NULL_HANDLE && isDeviceSuitable(wanted)) devices.insert(devices.begin(), wanted);
        else if (wanted != VK_NULL_HANDLE) log::get("VulkanDevice")->warn("the headset's GPU can't show the window; picking another");
    }

    // On an X server without DRI3 (a virtual display) a hardware GPU may crash when it first shows a frame: use a software
    // one (lavapipe) there, or stop with a plain message rather than crash.
    const bool noDri3 = xServerLacksDri3();
    bool skippedHardware = false;
    for (auto device : devices) {
        if (!isDeviceSuitable(device)) continue;
        if (noDri3) {
            VkPhysicalDeviceProperties dp{};
            vkGetPhysicalDeviceProperties(device, &dp);
            const char* mode = std::getenv("KHY_PRESENT_CHECK");
            const bool pretendHardware = mode && std::strcmp(mode, "pretend") == 0 && std::getenv("KHY_PRESENT_CHECK_CPU_IS_HARDWARE");
            if (dp.deviceType != VK_PHYSICAL_DEVICE_TYPE_CPU || pretendHardware) {
                log::get("VulkanDevice")->warn("skipping GPU '{}': this X display has no DRI3 (a virtual display such as Xvfb), where a hardware GPU can crash showing the first frame", dp.deviceName);
                skippedHardware = true;
                continue;
            }
        }
        m_physicalDevice = device;
        break;
    }

    if (m_physicalDevice == VK_NULL_HANDLE) {
        if (skippedHardware)
            throw std::runtime_error("this X display (a virtual display such as Xvfb) cannot show frames from a hardware GPU, and no software Vulkan "
                                     "driver (lavapipe) was found. Install mesa-vulkan-drivers' lavapipe and set VK_ICD_FILENAMES to lvp_icd.*.json, "
                                     "run on a real display, or set KHY_PRESENT_CHECK=0 to try the GPU anyway.");
        throw std::runtime_error("no suitable GPU found");
    }

    m_queueFamilies = findQueueFamilies(m_physicalDevice);

    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(m_physicalDevice, &props);
    m_timestampPeriodNs = static_cast<double>(props.limits.timestampPeriod);
    m_softwareRasterizer = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU;
    const VkSampleCountFlags counts = props.limits.framebufferColorSampleCounts & props.limits.framebufferDepthSampleCounts;
    for (VkSampleCountFlagBits s : { VK_SAMPLE_COUNT_8_BIT, VK_SAMPLE_COUNT_4_BIT, VK_SAMPLE_COUNT_2_BIT }) {
        if (counts & s) { m_maxSampleCount = s; break; }
    }
    log::get("VulkanDevice")->info("using device: {}", props.deviceName);
}

// VK_KHR_fragment_shading_rate with a shading-rate image the 3D pass can
// take (ENG-F06): the extension, the attachment and pipeline rates, a
// texel size of 8 to 16 pixels, and R8_UINT usable both as that image and
// as a compute shader's storage image. KHY_VRS=0 leaves it all off (the
// scene pass is then exactly as it was before ENG-F06).
template <class Has>
bool VulkanDevice::detectShadingRate(const Has& has) {
    m_shadingRate = false;
    const char* env = std::getenv("KHY_VRS");
    auto log = log::get("VulkanDevice");
    if (env && env[0] == '0') {
        log->info("variable-rate shading: off (KHY_VRS=0)");
        return false;
    }
    if (!has(VK_KHR_FRAGMENT_SHADING_RATE_EXTENSION_NAME) || !vkGetPhysicalDeviceFragmentShadingRatesKHR) {
        log->info("variable-rate shading: not available (no VK_KHR_fragment_shading_rate)");
        return false;
    }
    VkPhysicalDeviceFragmentShadingRateFeaturesKHR f{};
    f.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_FEATURES_KHR;
    VkPhysicalDeviceFeatures2 query{};
    query.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    query.pNext = &f;
    vkGetPhysicalDeviceFeatures2(m_physicalDevice, &query);
    VkPhysicalDeviceFragmentShadingRatePropertiesKHR p{};
    p.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_PROPERTIES_KHR;
    VkPhysicalDeviceProperties2 props{};
    props.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    props.pNext = &p;
    vkGetPhysicalDeviceProperties2(m_physicalDevice, &props);
    VkFormatProperties r8{};
    vkGetPhysicalDeviceFormatProperties(m_physicalDevice, VK_FORMAT_R8_UINT, &r8);
    const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_FRAGMENT_SHADING_RATE_ATTACHMENT_BIT_KHR | VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT;
    // The smallest texel of 8 pixels or more the GPU takes (8 on RDNA, 16 on some others).
    auto texel = [](uint32_t lo, uint32_t hi) {
        uint32_t t = 8;
        while (t < lo) t *= 2;
        return t <= hi && t <= 16 ? t : 0u;
    };
    const uint32_t tw = texel(p.minFragmentShadingRateAttachmentTexelSize.width, p.maxFragmentShadingRateAttachmentTexelSize.width);
    const uint32_t th = texel(p.minFragmentShadingRateAttachmentTexelSize.height, p.maxFragmentShadingRateAttachmentTexelSize.height);
    const char* missing = !f.attachmentFragmentShadingRate ? "no shading-rate image"
                        : !f.pipelineFragmentShadingRate   ? "no pipeline rate"
                        : (r8.optimalTilingFeatures & need) != need ? "R8_UINT not usable as a rate and storage image"
                        : tw == 0 || th == 0               ? "no texel size between 8 and 16"
                                                           : nullptr;
    if (missing) {
        log->info("variable-rate shading: not available ({})", missing);
        return false;
    }
    m_shadingRateTexel = { tw, th };
    m_shadingRateFeatures = {};
    m_shadingRateFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_FEATURES_KHR;
    m_shadingRateFeatures.pipelineFragmentShadingRate = VK_TRUE;
    m_shadingRateFeatures.attachmentFragmentShadingRate = VK_TRUE;
    // The rates the GPU has with one sample, for the log (the GPU picks the nearest it has itself).
    uint32_t count = 0;
    vkGetPhysicalDeviceFragmentShadingRatesKHR(m_physicalDevice, &count, nullptr);
    std::vector<VkPhysicalDeviceFragmentShadingRateKHR> rates(count);
    for (auto& r : rates) r.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FRAGMENT_SHADING_RATE_KHR;
    vkGetPhysicalDeviceFragmentShadingRatesKHR(m_physicalDevice, &count, rates.data());
    std::string list;
    for (const auto& r : rates)
        if (r.sampleCounts & VK_SAMPLE_COUNT_1_BIT) list += (list.empty() ? "" : " ") + std::to_string(r.fragmentSize.width) + "x" + std::to_string(r.fragmentSize.height);
    log->info("variable-rate shading: on ({}x{} pixel tiles; rates {})", tw, th, list);
    m_shadingRate = true;
    return true;
}

void VulkanDevice::createLogicalDevice() {
    std::set<uint32_t> uniqueFamilies = {
        m_queueFamilies.graphicsFamily(),
        m_queueFamilies.presentFamily()
    };
    if (m_queueFamilies.compute) uniqueFamilies.insert(*m_queueFamilies.compute);

    std::vector<VkDeviceQueueCreateInfo> queueCreateInfos;
    const float priorities[2] = { 1.0f, 1.0f };
    for (uint32_t family : uniqueFamilies) {
        VkDeviceQueueCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        info.queueFamilyIndex = family;
        info.queueCount = m_queueFamilies.compute && family == *m_queueFamilies.compute ? m_queueFamilies.computeIndex + 1 : 1;
        info.pQueuePriorities = priorities;
        queueCreateInfos.push_back(info);
    }

    VkPhysicalDeviceFeatures supportedFeatures{};
    vkGetPhysicalDeviceFeatures(m_physicalDevice, &supportedFeatures);

    VkPhysicalDeviceFeatures deviceFeatures{};
    deviceFeatures.largePoints = supportedFeatures.largePoints;   // particle point-sprites use gl_PointSize > 1.0
    deviceFeatures.wideLines = supportedFeatures.wideLines;       // handy for future debug-line rendering
    m_largePointsSupported = (supportedFeatures.largePoints == VK_TRUE);
    // Block-compressed textures (ENG-F60): desktop GPUs have them; phones
    // usually don't (KHY_TEXTURE_BC=0 tries the decode path anywhere).
    if (supportedFeatures.textureCompressionBC == VK_TRUE) {
        VkFormatProperties bc7{};
        vkGetPhysicalDeviceFormatProperties(m_physicalDevice, VK_FORMAT_BC7_SRGB_BLOCK, &bc7);
        const char* off = std::getenv("KHY_TEXTURE_BC");
        m_bc7Supported = (bc7.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) && !(off && std::string(off) == "0");
        deviceFeatures.textureCompressionBC = m_bc7Supported ? VK_TRUE : VK_FALSE;
    }
    // ASTC (ENG-F60): what phones sample; KHY_TEXTURE_ASTC=0 tries the decode path anywhere.
    if (supportedFeatures.textureCompressionASTC_LDR == VK_TRUE) {
        VkFormatProperties astc{};
        vkGetPhysicalDeviceFormatProperties(m_physicalDevice, VK_FORMAT_ASTC_4x4_SRGB_BLOCK, &astc);
        const char* off = std::getenv("KHY_TEXTURE_ASTC");
        m_astcSupported = (astc.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT) && !(off && std::string(off) == "0");
        deviceFeatures.textureCompressionASTC_LDR = m_astcSupported ? VK_TRUE : VK_FALSE;
    }
    deviceFeatures.samplerAnisotropy = supportedFeatures.samplerAnisotropy; // khy::Texture's sampler
    // GPU culling (docs/OPTIMIZATION.md #58): its indirect draws start at the
    // instance the culling pass wrote. Without it the CPU path draws.
    deviceFeatures.drawIndirectFirstInstance = supportedFeatures.drawIndirectFirstInstance;
    m_drawIndirectFirstInstance = supportedFeatures.drawIndirectFirstInstance == VK_TRUE;
    // Big crowds (khy::BigCrowdModule): one call draws every body at a level of detail; a loop without it.
    deviceFeatures.multiDrawIndirect = supportedFeatures.multiDrawIndirect;
    m_multiDrawIndirect = supportedFeatures.multiDrawIndirect == VK_TRUE;
    // Texture streaming (ENG-F61): model.frag writes which resolution it wanted into a buffer.
    deviceFeatures.fragmentStoresAndAtomics = supportedFeatures.fragmentStoresAndAtomics;
    m_fragmentStores = supportedFeatures.fragmentStoresAndAtomics == VK_TRUE;
    // FSR 3.1 (ENG-F14): its FP16 shaders use 16-bit ints, and it writes its
    // output through an image declared without a format; frame generation's
    // passes also read images declared so.
    deviceFeatures.shaderInt16 = supportedFeatures.shaderInt16;
    deviceFeatures.shaderStorageImageWriteWithoutFormat = supportedFeatures.shaderStorageImageWriteWithoutFormat;
    deviceFeatures.shaderStorageImageReadWithoutFormat = supportedFeatures.shaderStorageImageReadWithoutFormat;
    if (supportedFeatures.samplerAnisotropy == VK_TRUE) {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(m_physicalDevice, &props);
        m_maxSamplerAnisotropy = props.limits.maxSamplerAnisotropy;
    }

    // Inline ray tracing (ENG-F02), when the device has every piece of it:
    // the extensions, and the features asked for through a features chain.
    std::vector<const char*> extensions = kDeviceExtensions;
    VkPhysicalDeviceVulkan12Features v12{};
    v12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR as{};
    as.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
    VkPhysicalDeviceRayQueryFeaturesKHR rq{};
    rq.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    {
        VkPhysicalDeviceProperties props{};
        vkGetPhysicalDeviceProperties(m_physicalDevice, &props);
        uint32_t count = 0;
        vkEnumerateDeviceExtensionProperties(m_physicalDevice, nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> available(count);
        vkEnumerateDeviceExtensionProperties(m_physicalDevice, nullptr, &count, available.data());
        auto has = [&](const char* name) {
            return std::any_of(available.begin(), available.end(), [&](const VkExtensionProperties& e) { return std::strcmp(e.extensionName, name) == 0; });
        };
        const char* off = std::getenv("KHY_RAY_QUERY");
        const bool wanted = !(off && off[0] == '0');
        if (wanted && props.apiVersion >= VK_API_VERSION_1_2 && has(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) &&
            has(VK_KHR_RAY_QUERY_EXTENSION_NAME) && has(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME)) {
            // What the device has: one query down the same chain.
            VkPhysicalDeviceVulkan12Features s12{};
            s12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
            VkPhysicalDeviceAccelerationStructureFeaturesKHR sas{};
            sas.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR;
            VkPhysicalDeviceRayQueryFeaturesKHR srq{};
            srq.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR;
            s12.pNext = &sas;
            sas.pNext = &srq;
            VkPhysicalDeviceFeatures2 query{};
            query.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
            query.pNext = &s12;
            vkGetPhysicalDeviceFeatures2(m_physicalDevice, &query);
            m_rayQuery = s12.bufferDeviceAddress && s12.descriptorIndexing && s12.runtimeDescriptorArray &&
                         s12.shaderSampledImageArrayNonUniformIndexing && s12.descriptorBindingPartiallyBound &&
                         sas.accelerationStructure && srq.rayQuery;
        }
        if (m_rayQuery) {
            extensions.push_back(VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME);
            extensions.push_back(VK_KHR_RAY_QUERY_EXTENSION_NAME);
            extensions.push_back(VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
            v12.bufferDeviceAddress = VK_TRUE;
            v12.descriptorIndexing = VK_TRUE;
            v12.runtimeDescriptorArray = VK_TRUE;
            v12.shaderSampledImageArrayNonUniformIndexing = VK_TRUE;
            v12.descriptorBindingPartiallyBound = VK_TRUE;
            as.accelerationStructure = VK_TRUE;
            rq.rayQuery = VK_TRUE;
            v12.pNext = &as;
            as.pNext = &rq;
            features2.features = deviceFeatures;
            features2.pNext = &v12;
        }
        log::get("VulkanDevice")->info("inline ray tracing (VK_KHR_ray_query): {}", m_rayQuery ? "on" : wanted ? "not available" : "off (KHY_RAY_QUERY=0)");
        // FSR 2 (ENG-F14) picks FP16 and wave64 shaders whenever the device lists
        // them: turn the features (and the subgroup size extension) on so those
        // shaders are legal here.
        if (props.apiVersion >= VK_API_VERSION_1_2) {
            VkPhysicalDeviceVulkan11Features s11{};
            s11.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
            VkPhysicalDeviceVulkan12Features s12{};
            s12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
            VkPhysicalDeviceSubgroupSizeControlFeaturesEXT ssc{};
            ssc.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES_EXT;
            const bool sizeControl = has(VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME);
            s11.pNext = &s12;
            if (sizeControl) s12.pNext = &ssc;
            VkPhysicalDeviceFeatures2 query{};
            query.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
            query.pNext = &s11;
            vkGetPhysicalDeviceFeatures2(m_physicalDevice, &query);
            m_v11.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
            m_v11.storageBuffer16BitAccess = s11.storageBuffer16BitAccess;
            m_v11.uniformAndStorageBuffer16BitAccess = s11.uniformAndStorageBuffer16BitAccess;
            v12.shaderFloat16 = s12.shaderFloat16;
            // Buffer device addresses (core in 1.2): ray query needs them, and so
            // does the compute tracer that stands in for it (ENG-F86), which reads
            // skinned vertices by address. On wherever the device has them.
            if (s12.bufferDeviceAddress) v12.bufferDeviceAddress = VK_TRUE;
            m_bufferAddresses = m_rayQuery || s12.bufferDeviceAddress == VK_TRUE;
            const void* rest = m_rayQuery ? v12.pNext : nullptr; // ray query's structs, when on
            if (sizeControl) {
                extensions.push_back(VK_EXT_SUBGROUP_SIZE_CONTROL_EXTENSION_NAME);
                m_sizeControl.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_SIZE_CONTROL_FEATURES_EXT;
                m_sizeControl.subgroupSizeControl = ssc.subgroupSizeControl;
                m_sizeControl.computeFullSubgroups = ssc.computeFullSubgroups;
                m_sizeControl.pNext = const_cast<void*>(rest);
                v12.pNext = &m_sizeControl;
            } else {
                v12.pNext = const_cast<void*>(rest);
            }
            m_v11.pNext = &v12;
            // Variable-rate shading (ENG-F06, khy/ShadingRate.h): a shading-rate image in the 3D pass.
            if (detectShadingRate(has)) {
                extensions.push_back(VK_KHR_FRAGMENT_SHADING_RATE_EXTENSION_NAME);
                m_shadingRateFeatures.pNext = m_v11.pNext;
                m_v11.pNext = &m_shadingRateFeatures;
            }
            features2.features = deviceFeatures;
            features2.pNext = &m_v11;
            m_featureChain = true;
        }
        // Software ray tracing (ENG-F86): the compute BVH tracer, where there's
        // no ray query; KHY_SOFTWARE_RAYS=1 uses it even where there is (to
        // compare the two on one GPU), =0 never.
        const char* sw = std::getenv("KHY_SOFTWARE_RAYS");
        const bool swForced = sw && sw[0] == '1', swOff = sw && sw[0] == '0';
        m_softwareRays = m_bufferAddresses && !swOff && (!m_rayQuery || swForced);
        log::get("VulkanDevice")->info("software ray tracing (compute BVH): {}",
                                       m_softwareRays ? (m_rayQuery ? "on (KHY_SOFTWARE_RAYS=1, instead of ray query)" : "on")
                                       : m_rayQuery ? "not needed (ray query)"
                                       : swOff      ? "off (KHY_SOFTWARE_RAYS=0)"
                                                    : "not available (no buffer device addresses)");
    }

    // A portability driver (MoltenVK) must be told the game knows it is one.
    {
        uint32_t count = 0;
        vkEnumerateDeviceExtensionProperties(m_physicalDevice, nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> available(count);
        vkEnumerateDeviceExtensionProperties(m_physicalDevice, nullptr, &count, available.data());
        m_portabilitySubset = hasExtension(available, VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);
        if (m_portabilitySubset) {
            extensions.push_back(VK_KHR_PORTABILITY_SUBSET_EXTENSION_NAME);
            log::get("VulkanDevice")->info("portability driver (Vulkan on Metal or similar); it leaves out: {}", portabilityGaps(m_physicalDevice));
        }
    }

    if (!vulkanDeviceNeeds().deviceExtensions.empty()) {
        uint32_t count = 0;
        vkEnumerateDeviceExtensionProperties(m_physicalDevice, nullptr, &count, nullptr);
        std::vector<VkExtensionProperties> props(count);
        vkEnumerateDeviceExtensionProperties(m_physicalDevice, nullptr, &count, props.data());
        std::vector<std::string> available;
        available.reserve(props.size());
        for (const VkExtensionProperties& p : props) available.emplace_back(p.extensionName);
        addWanted(extensions, vulkanDeviceNeeds().deviceExtensions, available, "device");
    }

    VkDeviceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    createInfo.queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size());
    createInfo.pQueueCreateInfos = queueCreateInfos.data();
    // With ray query the features go down the chain instead.
    createInfo.pEnabledFeatures = (m_rayQuery || m_featureChain) ? nullptr : &deviceFeatures;
    createInfo.pNext = (m_rayQuery || m_featureChain) ? &features2 : nullptr;
    createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
    createInfo.ppEnabledExtensionNames = extensions.data();

    // Device layers are deprecated: the instance's validation layer covers the device
    // (VUID-VkDeviceCreateInfo-enabledLayerCount-12384).
    createInfo.enabledLayerCount = 0;

    VK_CHECK(vkCreateDevice(m_physicalDevice, &createInfo, nullptr, &m_device));
    pipelinecache::setShadingRateImage(m_shadingRate);

    vkGetDeviceQueue(m_device, m_queueFamilies.graphicsFamily(), 0, &m_graphicsQueue);
    vkGetDeviceQueue(m_device, m_queueFamilies.presentFamily(), 0, &m_presentQueue);
    if (m_queueFamilies.compute) vkGetDeviceQueue(m_device, *m_queueFamilies.compute, m_queueFamilies.computeIndex, &m_computeQueue);
}

void VulkanDevice::createAllocator() {
    VmaVulkanFunctions vulkanFunctions{};
    vulkanFunctions.vkGetInstanceProcAddr = vkGetInstanceProcAddr;
    vulkanFunctions.vkGetDeviceProcAddr = vkGetDeviceProcAddr;

    VmaAllocatorCreateInfo allocatorInfo{};
    allocatorInfo.physicalDevice = m_physicalDevice;
    allocatorInfo.device = m_device;
    allocatorInfo.instance = m_instance;
    allocatorInfo.pVulkanFunctions = &vulkanFunctions;
    // The version the device really has, up to the 1.2 the instance asks
    // for: many phones stop at Vulkan 1.1, and VMA must not call 1.2
    // functions there.
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(m_physicalDevice, &props);
    allocatorInfo.vulkanApiVersion = std::min<uint32_t>(VK_API_VERSION_1_2, VK_MAKE_API_VERSION(0, VK_API_VERSION_MAJOR(props.apiVersion),
                                                                                             VK_API_VERSION_MINOR(props.apiVersion), 0));

    // KHY_VRAM_BUDGET_MB=512: behave as if the GPU had only that much
    // video memory (docs/BENCHMARKS.md "Hardware profiles"). Docker can
    // limit cores and RAM but not VRAM, so the low-end profiles cap VMA's
    // device-local heaps instead: allocations past the cap fail exactly as
    // they would on the smaller card, and VMA's budget queries report it.
    VkPhysicalDeviceMemoryProperties memory{};
    vkGetPhysicalDeviceMemoryProperties(m_physicalDevice, &memory);
    std::vector<VkDeviceSize> heapLimits(memory.memoryHeapCount, VK_WHOLE_SIZE);
    if (const char* budget = std::getenv("KHY_VRAM_BUDGET_MB"); budget && *budget) {
        const VkDeviceSize bytes = VkDeviceSize(std::strtoull(budget, nullptr, 10)) * 1024u * 1024u;
        if (bytes > 0) {
            for (uint32_t i = 0; i < memory.memoryHeapCount; ++i)
                if (memory.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) heapLimits[i] = std::min(bytes, memory.memoryHeaps[i].size);
            allocatorInfo.pHeapSizeLimit = heapLimits.data();
            log::get("VulkanDevice")->info("VRAM budget: device-local heaps capped at {} MB (KHY_VRAM_BUDGET_MB)", bytes / (VkDeviceSize{ 1024 } * 1024));
        }
    }

    // Acceleration structures are built from buffer device addresses, and the software tracer reads by them.
    if (m_bufferAddresses) allocatorInfo.flags |= VMA_ALLOCATOR_CREATE_BUFFER_DEVICE_ADDRESS_BIT;
    VK_CHECK(vmaCreateAllocator(&allocatorInfo, &m_allocator));
}

void VulkanDevice::createCommandPool() {
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = m_queueFamilies.graphicsFamily();

    VK_CHECK(vkCreateCommandPool(m_device, &poolInfo, nullptr, &m_commandPool));
}

uint32_t VulkanDevice::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const {
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(m_physicalDevice, &memProps);

    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeFilter & (1u << i)) &&
            (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    throw std::runtime_error("failed to find suitable memory type");
}

void VulkanDevice::loadGpuProfilerFunctions() {
#if KHY_ENABLE_GPU_PROFILER
    if (!m_gpuProfilerEnabled) return;

    // These are the layer's own extension functions — volk's generated
    // loader has no idea they exist, so they're loaded by hand exactly
    // the way any Vulkan extension function is meant to be: through
    // vkGetDeviceProcAddr, not linked against directly.
    m_vkGetProfilerFrameDataEXT =
        reinterpret_cast<PFN_vkGetProfilerFrameDataEXT>(vkGetDeviceProcAddr(m_device, "vkGetProfilerFrameDataEXT"));
    m_vkFreeProfilerFrameDataEXT =
        reinterpret_cast<PFN_vkFreeProfilerFrameDataEXT>(vkGetDeviceProcAddr(m_device, "vkFreeProfilerFrameDataEXT"));

    if (!m_vkGetProfilerFrameDataEXT || !m_vkFreeProfilerFrameDataEXT) {
        log::get("VulkanDevice")->warn(
            "GPU profiler layer is active but vkGetProfilerFrameDataEXT/vkFreeProfilerFrameDataEXT "
            "could not be loaded — frame data queries will report invalid. The layer's own overlay "
            "should still work regardless.");
        m_gpuProfilerEnabled = false;
    }
#endif
}

namespace {
#if KHY_ENABLE_GPU_PROFILER
// Recursively counts actual leaf commands (draws/dispatches/copies —
// VK_PROFILER_REGION_TYPE_COMMAND_EXT) in the layer's returned region
// tree, skipping over the render-pass/pipeline/command-buffer grouping
// levels above them. This is the real "how many draw calls" number,
// not a proxy for it.
uint32_t countCommandRegions(const VkProfilerRegionDataEXT& region) {
    uint32_t count = (region.regionType == VK_PROFILER_REGION_TYPE_COMMAND_EXT) ? 1 : 0;
    for (uint32_t i = 0; i < region.subregionCount; ++i) {
        count += countCommandRegions(region.pSubregions[i]);
    }
    return count;
}
#endif
} // namespace

VulkanDevice::GpuProfilerFrameSummary VulkanDevice::queryGpuProfilerFrameSummary() const {
    GpuProfilerFrameSummary summary;
#if KHY_ENABLE_GPU_PROFILER
    if (!m_gpuProfilerEnabled || !m_vkGetProfilerFrameDataEXT || !m_vkFreeProfilerFrameDataEXT) {
        return summary;
    }

    VkProfilerDataEXT data{};
    data.sType = VK_STRUCTURE_TYPE_PROFILER_DATA_EXT;

    if (m_vkGetProfilerFrameDataEXT(m_device, &data) == VK_SUCCESS) {
        summary.valid = true;
        // "duration" isn't documented with explicit units in
        // VkProfilerEXT.h; inferred as milliseconds from matching this
        // engine's own timestamp-query GPU timing and the layer's own
        // overlay display convention (see docs/HISTORY.md) — not an assumption
        // taken from an authoritative doc string, worth remembering if
        // the numbers ever look off by 1000x.
        summary.frameDurationMs = data.frame.duration;
        summary.commandCount = countCommandRegions(data.frame);
        m_vkFreeProfilerFrameDataEXT(m_device, &data);
    }
#endif
    return summary;
}

} // namespace khy
