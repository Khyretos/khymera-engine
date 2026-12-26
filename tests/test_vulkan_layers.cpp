// Task 149: an optional instance layer (the GPU profiler) whose manifest is
// registered but whose library does not load. The instance is made without
// it, and the machine's broken install is one info line, never a warning in
// the editor's Problems.

#include "TestEnv.h"
#include "khy/Log.h"
#include "VulkanDevice.h"
#include "Buffer.h"
#include "VulkanGpuDevice.h"
#include "khy/Window.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <vector>

#ifdef _WIN32
#include <windows.h>
// setenv/unsetenv are POSIX; Windows has _putenv_s ("" removes the variable).
#include <cstdlib>
[[maybe_unused]] static int setenv(const char* name, const char* value, int) { return _putenv_s(name, value); }
[[maybe_unused]] static int unsetenv(const char* name) { return _putenv_s(name, ""); }
#endif

using namespace khy;

namespace {

constexpr const char* kBrokenLayer = "VK_LAYER_KHY_test_broken";

bool layerListed(const char* name) {
    uint32_t n = 0;
    vkEnumerateInstanceLayerProperties(&n, nullptr);
    std::vector<VkLayerProperties> props(n);
    vkEnumerateInstanceLayerProperties(&n, props.data());
    for (const VkLayerProperties& p : props)
        if (std::strcmp(p.layerName, name) == 0) return true;
    return false;
}

// A layer manifest the loader lists, pointing at a library that isn't there:
// what a half-removed VulkanProfiler install looks like.
class BrokenLayer {
public:
    BrokenLayer() {
        m_dir = khy_test::tempRoot() / ("khy-broken-layer-" + std::to_string(::getpid()));
        std::filesystem::create_directories(m_dir);
        std::ofstream(m_dir / "broken_layer.json") << R"({
  "file_format_version": "1.2.0",
  "layer": {
    "name": "VK_LAYER_KHY_test_broken",
    "type": "GLOBAL",
    "library_path": "./libVkLayer_khy_test_broken_not_there.so",
    "api_version": "1.3.0",
    "implementation_version": "1",
    "description": "khy_tests: a registered layer with no library behind it"
  }
})";
        if (const char* old = std::getenv("VK_ADD_LAYER_PATH")) m_old = old;
        ::setenv("VK_ADD_LAYER_PATH", m_dir.string().c_str(), 1);
    }
    ~BrokenLayer() {
        if (m_old.empty()) ::unsetenv("VK_ADD_LAYER_PATH");
        else ::setenv("VK_ADD_LAYER_PATH", m_old.c_str(), 1);
        std::error_code ec;
        std::filesystem::remove_all(m_dir, ec);
    }

private:
    std::filesystem::path m_dir;
    std::string m_old;
};

VkInstanceCreateInfo instanceInfo(const VkApplicationInfo& app, const std::vector<const char*>& layers) {
    VkInstanceCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &app;
    info.enabledLayerCount = static_cast<uint32_t>(layers.size());
    info.ppEnabledLayerNames = layers.data();
    return info;
}

// The skipped-layer lines written after `afterSeq` (the store fills on the
// logging thread: waits up to 2 s for `want` of them).
std::vector<log::Entry> skippedLines(uint64_t afterSeq, size_t want) {
    std::vector<log::Entry> out;
    for (int i = 0; i < 2000; ++i) {
        out.clear();
        for (const log::Entry& e : log::entriesSince(afterSeq))
            if (e.text.find("does not load on this machine") != std::string::npos) out.push_back(e);
        if (out.size() >= want) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return out;
}

// The Vulkan loader ignores VK_LAYER_PATH / VK_ADD_LAYER_PATH in an elevated process (Windows "Run as administrator", or a
// setuid program on Linux), so the fake layer can't be put in front of it there (G523: the Windows helper's elevated
// shell). Such a run skips the test that needs the layer listed rather than failing it.
bool layerPathIgnored() {
#ifdef _WIN32
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    const bool elevated = GetTokenInformation(token, TokenElevation, &elevation, sizeof elevation, &size) && elevation.TokenIsElevated;
    CloseHandle(token);
    return elevated;
#else
    return getuid() != geteuid() || getgid() != getegid();
#endif
}

// What the loader answers for a layer that is listed but does not load: -6 on Linux, -1 from the Windows loader.
bool brokenLayerAnswer(VkResult r) { return r == VK_ERROR_LAYER_NOT_PRESENT || r == VK_ERROR_OUT_OF_HOST_MEMORY; }

// A machine with the loader but no Vulkan driver at all (GitHub's release-build and shipping-build runners): the loader answers
// VK_ERROR_INCOMPATIBLE_DRIVER before it looks at any layer, so what it says of a broken layer can't be seen there. Wine without
// a driver answers VK_ERROR_INITIALIZATION_FAILED (the Windows package's tests). Asked with no layer named, so a machine that has a driver never skips. build-test-and-coverage has a software driver and runs these tests.
bool noVulkanDriver() {
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.apiVersion = VK_API_VERSION_1_0;
    const VkInstanceCreateInfo info = instanceInfo(app, {});
    VkInstance instance = VK_NULL_HANDLE;
    const VkResult r = vkCreateInstance(&info, nullptr, &instance);
    if (r == VK_SUCCESS) {
        volkLoadInstanceOnly(instance);
        vkDestroyInstance(instance, nullptr);
    }
    return r == VK_ERROR_INCOMPATIBLE_DRIVER || r == VK_ERROR_INITIALIZATION_FAILED;
}

} // namespace

TEST(VulkanLayers, ABrokenOptionalLayerIsLeftOutAndTheInstanceIsMadeWithoutIt) {
    if (volkInitialize() != VK_SUCCESS) GTEST_SKIP() << "no Vulkan loader on this machine";
    if (noVulkanDriver()) GTEST_SKIP() << "no Vulkan driver on this machine: the loader stops before it looks at a layer";
    BrokenLayer broken;
    if (!layerListed(kBrokenLayer) && layerPathIgnored())
        GTEST_SKIP() << "this process runs elevated (administrator / setuid): the Vulkan loader ignores VK_ADD_LAYER_PATH, so the "
                        "fake layer can't be listed; run khy_tests from a normal shell";
    ASSERT_TRUE(layerListed(kBrokenLayer)) << "the loader should list the fake layer from VK_ADD_LAYER_PATH";

    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.apiVersion = VK_API_VERSION_1_0;
    const std::vector<const char*> layers = { kBrokenLayer };
    const VkInstanceCreateInfo info = instanceInfo(app, layers);

    VkInstance instance = VK_NULL_HANDLE;
    const OptionalLayerResult made = createInstanceWithOptionalLayer(info, kBrokenLayer, nullptr, nullptr, &instance);
    // -6, what soucouyant's profiler layer gives; the Windows loader answers -1 (out of host memory) for a layer whose
    // library does not load (MSYS2 khy_tests, n76). Either way the layer is dropped and the instance made without it.
    EXPECT_TRUE(brokenLayerAnswer(made.withLayer)) << made.withLayer;
    EXPECT_TRUE(made.dropped);
    // Without the layer: an instance, or a failure that is not the layer's.
    EXPECT_FALSE(brokenLayerAnswer(made.result)) << made.result;
    if (made.result == VK_SUCCESS) {
        ASSERT_NE(instance, VK_NULL_HANDLE);
        volkLoadInstanceOnly(instance);
        vkDestroyInstance(instance, nullptr);
    }
    EXPECT_EQ(info.enabledLayerCount, 1u) << "the caller's create info is left as it was";
}

TEST(VulkanLayers, AFailureWithoutTheOptionalLayerIsNotRetried) {
    if (volkInitialize() != VK_SUCCESS) GTEST_SKIP() << "no Vulkan loader on this machine";
    if (noVulkanDriver()) GTEST_SKIP() << "no Vulkan driver on this machine: the loader stops before it looks at a layer";
    BrokenLayer broken;
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.apiVersion = VK_API_VERSION_1_0;
    // The broken layer is asked for, but the optional one named is another:
    // the failure is reported as it is, nothing is dropped.
    const std::vector<const char*> layers = { kBrokenLayer };
    VkInstance instance = VK_NULL_HANDLE;
    const OptionalLayerResult made = createInstanceWithOptionalLayer(instanceInfo(app, layers), "VK_LAYER_KHY_some_other", nullptr, nullptr, &instance);
    EXPECT_FALSE(made.dropped);
    EXPECT_TRUE(brokenLayerAnswer(made.result)) << made.result;
}

TEST(VulkanLayers, ASkippedLayerIsOneInfoLineAndNoProblem) {
    const uint64_t before = log::lastSeq();
    const uint32_t warningsBefore = log::problemCounts().warnings;
    const bool first = noteSkippedLayer(kBrokenLayer, VK_ERROR_LAYER_NOT_PRESENT);
    EXPECT_FALSE(noteSkippedLayer(kBrokenLayer, VK_ERROR_LAYER_NOT_PRESENT)) << "once per process";
    EXPECT_FALSE(noteSkippedLayer("VK_LAYER_PROFILER_unified", VK_ERROR_LAYER_NOT_PRESENT));
    // A run whose real profiler layer was skipped earlier (soucouyant's
    // everything build) has used up the one line: then none comes here.
    const std::vector<log::Entry> lines = skippedLines(before, first ? 1 : 0);
    EXPECT_EQ(lines.size(), first ? 1u : 0u);
    for (const log::Entry& e : lines) {
        EXPECT_EQ(e.level, spdlog::level::info);
        EXPECT_EQ(e.module, "VulkanDevice");
        EXPECT_NE(e.text.find("VkResult -6"), std::string::npos) << e.text;
    }
    EXPECT_EQ(log::problemCounts().warnings, warningsBefore) << "the Problems panel stays as it was";
}

// G72: a swapchain resize no longer waits for the GPU, so a pipeline dropped while a frame may still have it bound must wait on the
// device's deferred list (b46 showed "vkDestroyPipeline ... in use" the moment a 2D project opened).
TEST(VulkanPipelines, ADroppedPipelineWaitsOnTheDeferredListUntilTheFramesAreDone) {
    std::unique_ptr<khy::Window> window;
    std::unique_ptr<khy::VulkanDevice> device;
    try {
        window = std::make_unique<khy::Window>("khy pipeline defer test", 64, 64);
        device = std::make_unique<khy::VulkanDevice>(*window, false);
    } catch (const std::exception& e) {
        GTEST_SKIP() << "no Vulkan device: " << e.what();
    }
    const size_t before = device->deferredCount();
    { khy::rhi::VulkanComputePipeline p(device->device(), VK_NULL_HANDLE, VK_NULL_HANDLE, device.get()); } // null handles: nothing real to destroy
    { khy::rhi::VulkanGraphicsPipeline p(device->device(), VK_NULL_HANDLE, VK_NULL_HANDLE, device.get()); }
    EXPECT_EQ(device->deferredCount(), before + 2) << "both went to the deferred list, not destroyed on the spot";
    { khy::rhi::VulkanGraphicsPipeline p(device->device(), VK_NULL_HANDLE, VK_NULL_HANDLE); } // no owner: destroyed at once
    EXPECT_EQ(device->deferredCount(), before + 2);
    for (uint64_t i = 0; i + 1 < khy::VulkanDevice::deferFrames(); ++i) device->sweepDeferred();
    EXPECT_EQ(device->deferredCount(), before + 2) << "still waiting while a frame in flight may use them";
    device->sweepDeferred();
    EXPECT_EQ(device->deferredCount(), before) << "gone once the frames in flight are done";
}

// b62's Chaos Buddies films: "vkDestroyBuffer(): can't be called on VkBuffer ... currently in use by VkCommandBuffer" ten times at the
// first shots. A buffer that is replaced by a bigger one (the screenshot readback, the GPU culling pools) may be named by commands already
// recorded into the frame's command buffer, so it waits on the deferred list like a dropped pipeline.
TEST(VulkanBuffers, AReplacedBufferWaitsOnTheDeferredListUntilTheFramesAreDone) {
    std::unique_ptr<khy::Window> window;
    std::unique_ptr<khy::VulkanDevice> device;
    try {
        window = std::make_unique<khy::Window>("khy buffer retire test", 64, 64);
        device = std::make_unique<khy::VulkanDevice>(*window, false);
    } catch (const std::exception& e) {
        GTEST_SKIP() << "no Vulkan device: " << e.what();
    }
    const size_t before = device->deferredCount();
    auto buffer = std::make_unique<khy::Buffer>(*device, 256, VK_BUFFER_USAGE_TRANSFER_DST_BIT, khy::BufferMemory::Readback);
    device->retire(std::move(buffer));
    device->retire(std::unique_ptr<khy::Buffer>()); // nothing to keep: nothing waits
    EXPECT_EQ(device->deferredCount(), before + 1) << "kept, not destroyed on the spot";
    for (uint64_t i = 0; i + 1 < khy::VulkanDevice::deferFrames(); ++i) device->sweepDeferred();
    EXPECT_EQ(device->deferredCount(), before + 1) << "still waiting while a frame in flight may use it";
    device->sweepDeferred();
    EXPECT_EQ(device->deferredCount(), before) << "gone once the frames in flight are done";
}

// R55: a second dent in a car, a change of clothes and a new hair colour drop buffers and bind groups in the middle of a frame,
// while the frame before may still draw with them. Whoever owns them need not know: the device keeps both until those are done.
TEST(VulkanBuffers, ADroppedBufferAndBindGroupWaitUntilTheFramesAreDone) {
    std::unique_ptr<khy::Window> window;
    std::unique_ptr<khy::VulkanDevice> device;
    try {
        window = std::make_unique<khy::Window>("khy buffer drop test", 64, 64);
        device = std::make_unique<khy::VulkanDevice>(*window, false);
    } catch (const std::exception& e) {
        GTEST_SKIP() << "no Vulkan device: " << e.what();
    }
    auto gpu = std::make_unique<khy::rhi::VulkanGpuDevice>(*device);
    const size_t before = device->deferredCount();
    auto buffer = gpu->createBuffer({ 256, khy::rhi::kUniformBuffer, khy::rhi::Memory::Upload });
    const khy::rhi::BindingLayout binding{ .binding = 0, .type = khy::rhi::BindingType::UniformBuffer, .stages = khy::rhi::kFragment };
    const auto layout = gpu->createBindGroupLayout({ &binding, 1 });
    const khy::rhi::BindGroup group = gpu->createBindGroup(*layout);
    ASSERT_TRUE(group.handle);
    buffer.reset();
    gpu->releaseBindGroup(group);
    gpu->releaseBindGroup(group); // given back already: nothing more waits
    EXPECT_EQ(device->deferredCount(), before + 2) << "both kept, not destroyed on the spot";
    for (uint64_t i = 0; i + 1 < khy::VulkanDevice::deferFrames(); ++i) device->sweepDeferred();
    EXPECT_EQ(device->deferredCount(), before + 2) << "still waiting while a frame in flight may use them";
    device->sweepDeferred();
    EXPECT_EQ(device->deferredCount(), before) << "gone once the frames in flight are done";

    // At the end of a program: a group given back just before its pools go, and something retired that holds a buffer itself.
    const khy::rhi::BindGroup last = gpu->createBindGroup(*layout);
    gpu->releaseBindGroup(last);
    device->retire(std::make_unique<std::unique_ptr<khy::rhi::Buffer>>(gpu->createBuffer({ 256, khy::rhi::kUniformBuffer, khy::rhi::Memory::Upload })));
    gpu.reset();
    device->flushDeferred();
    EXPECT_EQ(device->deferredCount(), 0u) << "what a flushed object held went too";
}

// G749: the Gamescope WSI layer forces VK_EXT_swapchain_maintenance1 on every
// device; the instance must then carry VK_EXT_surface_maintenance1 (and
// VK_KHR_get_surface_capabilities2), or validation gives 2 errors.
TEST(VulkanSurfaceMaintenance, AWindowedInstanceGetsTheWholeSetWhenTheDriverHasIt) {
    const std::vector<std::string> available = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME,
                                                VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME};
    const std::vector<const char*> enabled = {VK_KHR_SURFACE_EXTENSION_NAME};
    const std::vector<const char*> add = surfaceMaintenanceExtensions(available, enabled);
    ASSERT_EQ(add.size(), 2u);
    EXPECT_STREQ(add[0], VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME);
    EXPECT_STREQ(add[1], VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
}

TEST(VulkanSurfaceMaintenance, NothingIsAddedTwiceNorWithoutTheWholeSetNorWithoutASurface) {
    const std::vector<std::string> all = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME,
                                          VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME};
    // Already enabled (a window system that asks for capabilities2 itself).
    const std::vector<const char*> withCaps2 = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME};
    const auto add = surfaceMaintenanceExtensions(all, withCaps2);
    ASSERT_EQ(add.size(), 1u);
    EXPECT_STREQ(add[0], VK_EXT_SURFACE_MAINTENANCE_1_EXTENSION_NAME);
    // The driver lacks surface_maintenance1: add nothing, not half the set.
    const std::vector<std::string> noMaint = {VK_KHR_SURFACE_EXTENSION_NAME, VK_KHR_GET_SURFACE_CAPABILITIES_2_EXTENSION_NAME};
    EXPECT_TRUE(surfaceMaintenanceExtensions(noMaint, {VK_KHR_SURFACE_EXTENSION_NAME}).empty());
    // A headless instance (no VK_KHR_surface) needs none of it.
    EXPECT_TRUE(surfaceMaintenanceExtensions(all, {}).empty());
}
