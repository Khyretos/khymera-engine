#include "kke/PipelineCache.h"

#include "kke/Hash.h"
#include "kke/Log.h"
#include "kke/ModelCache.h"
#include "kke/Platform.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <mutex>

namespace kke::pipelinecache {

namespace {

constexpr char kMagic[8] = { 'K', 'K', 'E', 'P', 'S', 'O', '0', '1' };
constexpr size_t kHeader = sizeof kMagic + 2 * sizeof(uint64_t); // magic, size, hash
// The driver's own header (VkPipelineCacheHeaderVersionOne): size, version,
// vendor, device, then the pipeline cache UUID.
constexpr size_t kDriverHeader = 16 + VK_UUID_SIZE;

std::mutex g_lock; // open / save / close; creating pipelines needs none
// Atomic because handle() reads them without the lock.
std::atomic<VkDevice> g_device{ VK_NULL_HANDLE };
std::atomic<VkPipelineCache> g_cache{ VK_NULL_HANDLE };
std::string g_path;
size_t g_loaded = 0;
std::atomic<uint32_t> g_built{ 0 };
std::atomic<uint64_t> g_buildNs{ 0 };
uint32_t g_savedAt = 0; // g_built at the last save (or at open)
std::atomic<bool> g_shadingRate{ false }; // ENG-F06

uint32_t readU32(const uint8_t* p) {
    uint32_t v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

template <class Create>
VkResult timed(Create&& create) {
    const auto start = std::chrono::steady_clock::now();
    const VkResult r = create();
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count();
    g_buildNs.fetch_add(static_cast<uint64_t>(ns), std::memory_order_relaxed);
    g_built.fetch_add(1, std::memory_order_relaxed);
    return r;
}

void saveLocked() {
    const VkPipelineCache cache = g_cache.load();
    const VkDevice device = g_device.load();
    if (!cache || g_path.empty() || g_built.load() == g_savedAt) return;
    size_t size = 0;
    if (vkGetPipelineCacheData(device, cache, &size, nullptr) != VK_SUCCESS || size == 0) return;
    std::vector<uint8_t> data(size);
    if (vkGetPipelineCacheData(device, cache, &size, data.data()) != VK_SUCCESS) return;
    data.resize(size);
    if (modelcache::writeAtomically(g_path, wrap(data))) g_savedAt = g_built.load();
    else log::get("PipelineCache")->warn("could not write {}", g_path);
}

} // namespace

std::string folder() {
    if (const char* v = std::getenv("KKE_PIPELINE_CACHE"); v && *v) return std::string(v) == "0" ? std::string() : std::string(v);
    const std::string base = platform::userCacheDir();
    return base.empty() ? std::string() : base + "/kk-engine/pipelines";
}

std::string pathFor(const VkPhysicalDeviceProperties& gpu) {
    const std::string dir = folder();
    if (dir.empty()) return {};
    char name[64];
    std::snprintf(name, sizeof name, "%04x-%04x-%08x.kkp", gpu.vendorID, gpu.deviceID, gpu.driverVersion);
    return (std::filesystem::path(dir) / name).string();
}

std::vector<uint8_t> wrap(const std::vector<uint8_t>& driverData) {
    std::vector<uint8_t> out(kHeader + driverData.size());
    const uint64_t size = driverData.size();
    const uint64_t hash = hash64(driverData.data(), driverData.size());
    std::memcpy(out.data(), kMagic, sizeof kMagic);
    std::memcpy(out.data() + sizeof kMagic, &size, sizeof size);
    std::memcpy(out.data() + sizeof kMagic + sizeof size, &hash, sizeof hash);
    if (!driverData.empty()) std::memcpy(out.data() + kHeader, driverData.data(), driverData.size());
    return out;
}

std::vector<uint8_t> unwrap(const std::vector<uint8_t>& file, const VkPhysicalDeviceProperties& gpu) {
    if (file.size() < kHeader + kDriverHeader || std::memcmp(file.data(), kMagic, sizeof kMagic) != 0) return {};
    uint64_t size = 0, hash = 0;
    std::memcpy(&size, file.data() + sizeof kMagic, sizeof size);
    std::memcpy(&hash, file.data() + sizeof kMagic + sizeof size, sizeof hash);
    if (size != file.size() - kHeader) return {};
    const uint8_t* d = file.data() + kHeader;
    if (hash64(d, static_cast<size_t>(size)) != hash) return {};
    // Drivers check this themselves, but not every driver does it well, and
    // a damaged cache handed to one can crash it: check it here too.
    if (readU32(d) < kDriverHeader || readU32(d + 4) != VK_PIPELINE_CACHE_HEADER_VERSION_ONE || readU32(d + 8) != gpu.vendorID ||
        readU32(d + 12) != gpu.deviceID || std::memcmp(d + 16, gpu.pipelineCacheUUID, VK_UUID_SIZE) != 0)
        return {};
    return std::vector<uint8_t>(d, d + size);
}

void open(VkPhysicalDevice gpu, VkDevice device) {
    std::lock_guard lock(g_lock);
    if (g_cache.load()) return; // another device has it
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(gpu, &props);
    g_path = pathFor(props);
    std::vector<uint8_t> data;
    if (!g_path.empty()) {
        const std::vector<uint8_t> file = modelcache::readAll(g_path);
        data = unwrap(file, props);
        if (!file.empty() && data.empty()) log::get("PipelineCache")->info("{} is from another driver or damaged: starting empty", g_path);
    }
    VkPipelineCacheCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO;
    info.initialDataSize = data.size();
    info.pInitialData = data.empty() ? nullptr : data.data();
    VkPipelineCache cache = VK_NULL_HANDLE;
    if (vkCreatePipelineCache(device, &info, nullptr, &cache) != VK_SUCCESS) {
        // The driver refused the data after all: start empty.
        info.initialDataSize = 0;
        info.pInitialData = nullptr;
        data.clear();
        if (vkCreatePipelineCache(device, &info, nullptr, &cache) != VK_SUCCESS) cache = VK_NULL_HANDLE;
    }
    g_cache = cache;
    g_device = cache ? device : VK_NULL_HANDLE;
    g_loaded = data.size();
    g_built = 0;
    g_buildNs = 0;
    g_savedAt = 0;
}

void save() {
    std::lock_guard lock(g_lock);
    saveLocked();
}

void close(VkDevice device) {
    std::lock_guard lock(g_lock);
    if (!g_cache.load() || device != g_device.load()) return;
    saveLocked();
    vkDestroyPipelineCache(device, g_cache.load(), nullptr);
    g_cache = VK_NULL_HANDLE;
    g_device = VK_NULL_HANDLE;
    g_path.clear();
}

VkPipelineCache handle(VkDevice device) {
    // Set before any pipeline is made and cleared after the last one: no lock.
    return device == g_device.load() ? g_cache.load() : VK_NULL_HANDLE;
}

void setShadingRateImage(bool on) { g_shadingRate = on; }
bool shadingRateImage() { return g_shadingRate.load(); }

VkResult createGraphics(VkDevice device, const VkGraphicsPipelineCreateInfo* info, VkPipeline* pipeline) {
    if (!g_shadingRate.load() || !info) return timed([&] { return vkCreateGraphicsPipelines(device, handle(device), 1, info, nullptr, pipeline); });
    for (auto* p = static_cast<const VkBaseInStructure*>(info->pNext); p; p = p->pNext)
        if (p->sType == VK_STRUCTURE_TYPE_PIPELINE_FRAGMENT_SHADING_RATE_STATE_CREATE_INFO_KHR)
            return timed([&] { return vkCreateGraphicsPipelines(device, handle(device), 1, info, nullptr, pipeline); });
    // The shading-rate image decides (ENG-F06): pipeline 1x1, KEEP the primitive's (none), REPLACE with the image's.
    VkPipelineFragmentShadingRateStateCreateInfoKHR rate{};
    rate.sType = VK_STRUCTURE_TYPE_PIPELINE_FRAGMENT_SHADING_RATE_STATE_CREATE_INFO_KHR;
    rate.pNext = info->pNext;
    rate.fragmentSize = { 1, 1 };
    rate.combinerOps[0] = VK_FRAGMENT_SHADING_RATE_COMBINER_OP_KEEP_KHR;
    rate.combinerOps[1] = VK_FRAGMENT_SHADING_RATE_COMBINER_OP_REPLACE_KHR;
    VkGraphicsPipelineCreateInfo chained = *info;
    chained.pNext = &rate;
    return timed([&] { return vkCreateGraphicsPipelines(device, handle(device), 1, &chained, nullptr, pipeline); });
}

VkResult createCompute(VkDevice device, const VkComputePipelineCreateInfo* info, VkPipeline* pipeline) {
    return timed([&] { return vkCreateComputePipelines(device, handle(device), 1, info, nullptr, pipeline); });
}

Stats stats() {
    Stats s;
    s.built = g_built.load(std::memory_order_relaxed);
    s.buildMs = static_cast<double>(g_buildNs.load(std::memory_order_relaxed)) / 1e6;
    std::lock_guard lock(g_lock);
    s.loadedBytes = g_loaded;
    return s;
}

} // namespace kke::pipelinecache
