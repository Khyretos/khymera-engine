// Task 124, shader safety: khy::MpmWater on the GPU (engine/shaders/mpm_*.comp)
// with broken particles. A NaN position used to make mpm_p2g_tiled.comp and
// mpm_p2g.comp write outside the grid (int(floor(NaN)) is undefined in
// SPIR-V; robust buffer access is off), and mpm_g2p.comp read outside it.
// Now the NaN counts as at the low wall and the particle comes back to rest
// there, as on the CPU.
//
// Needs a Vulkan device (lavapipe is enough: KHY_MPM_GPU=1 lets the water
// run on a software GPU) and the built shaders next to the tests; skips
// without them. Run with KHY_GPU_AV=1 and the validation layer installed,
// the layer checks every index these shaders use and the test fails on
// any error it reports (tools/ci/gpu_av_demos.sh does this for the demos).

#include "khy/MpmWater.h"
#include "khy/MpmWaterGpu.h"
#include "khy/RuntimeFolder.h"
#include "VulkanDevice.h"
#include "VulkanGpuDevice.h"
#include "khy/Window.h"

#include <gtest/gtest.h>

#include <cmath>
#include <exception>
#include <filesystem>
#include <limits>
#include <memory>
#include <string>

namespace {

struct Gpu {
    std::unique_ptr<khy::Window> window;
    std::unique_ptr<khy::VulkanDevice> device;
    std::unique_ptr<khy::rhi::VulkanGpuDevice> gpu; // the engine's view of `device`
    std::shared_ptr<khy::MpmWaterGpu> water;
    std::string why;
};

// One window and device for the suite, made and destroyed while the test
// runs (not at static destruction, after the log is gone).
std::unique_ptr<Gpu> openGpu() {
    auto out = std::make_unique<Gpu>();
    if (!std::filesystem::exists("shaders/mpm_p2g_tiled.comp.spv")) {
        out->why = "no shaders/mpm_*.spv here (run from the build's bin folder)";
        return out;
    }
    try {
        out->window = std::make_unique<khy::Window>("khy mpm gpu test", 64, 64);
        out->device = std::make_unique<khy::VulkanDevice>(*out->window, false);
    } catch (const std::exception& e) {
        out->why = std::string("no Vulkan device: ") + e.what();
        out->device.reset();
        out->window.reset();
        return out;
    }
    khy::setEnvironment("KHY_MPM_GPU", "1"); // lavapipe too
    out->gpu = std::make_unique<khy::rhi::VulkanGpuDevice>(*out->device);
    out->water = khy::MpmWaterGpu::create(*out->gpu);
    if (!out->water) out->why = "MpmWaterGpu::create gave nothing";
    return out;
}

khy::MpmWater::Params tank() {
    khy::MpmWater::Params p;
    p.boundsMin = glm::vec3(0.0f);
    p.boundsMax = glm::vec3(0.6f, 0.8f, 0.3f);
    p.cellSize = 0.05f;
    return p;
}

bool finite3(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

} // namespace

TEST(MpmWaterGpu, ABrokenParticleNeverLeavesTheGridOrSpreads) {
    const std::unique_ptr<Gpu> held = openGpu();
    Gpu& g = *held;
    if (!g.water) GTEST_SKIP() << g.why;
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    const uint64_t errorsBefore = khy::VulkanDevice::validationErrors();
    // Sorted: mpm_p2g_tiled.comp (the default); unsorted: mpm_p2g.comp.
    for (bool sorted : { true, false })
        for (bool thermal : { false, true }) {
            g.water->setSorted(sorted);
            khy::MpmWater::Params p = tank();
            p.thermal = thermal;
            khy::MpmWater w(p);
            w.fill(glm::vec3(0.0f), glm::vec3(0.6f, 0.2f, 0.3f));
            const size_t sane = w.size();
            w.add(glm::vec3(nan, 0.1f, 0.1f));
            w.add(glm::vec3(nan));
            w.add(glm::vec3(0.3f, 0.1f, 0.15f), glm::vec3(nan, 0.0f, 0.0f));
            w.add(glm::vec3(0.2f, 0.15f, 0.1f), glm::vec3(0.0f, -inf, 0.0f));
            khy::MpmWater::Body box;
            box.halfExtents = glm::vec3(0.06f);
            box.position = glm::vec3(0.3f, 0.25f, 0.15f);
            box.mass = 400.0f * 0.12f * 0.12f * 0.12f;
            w.bodies().push_back(box);
            w.setGpu(g.water);
            const float dt = 1.0f / 60.0f;
            for (int i = 0; i < 10; ++i) w.step(dt);
            // A software GPU (llvmpipe on the Windows runner, n76) can take more than the second a step may: each such
            // step is skipped (the water waits). Step on until one is done, for at most 30 skips more.
            for (int i = 0; i < 30 && w.stats().gpuSteps == 0; ++i) w.step(dt);
            w.setGpu(nullptr); // the particles back from the GPU
            if (w.stats().gpuSteps == 0) GTEST_SKIP() << "this GPU never finished a water step within a second (" << w.stats().gpuLate << " late)";
            ASSERT_EQ(w.size(), sane + 4);
            const glm::vec3 lo = p.boundsMin, hi = p.boundsMax;
            for (size_t i = 0; i < w.size(); ++i) {
                const glm::vec3 x = w.positions()[i], v = w.velocities()[i];
                ASSERT_TRUE(finite3(x) && finite3(v) && std::isfinite(w.volumes()[i]))
                    << "particle " << i << ", sorted " << sorted << ", thermal " << thermal;
                EXPECT_TRUE(x.x >= lo.x && x.y >= lo.y && x.z >= lo.z && x.x <= hi.x && x.y <= hi.y && x.z <= hi.z) << "particle " << i;
                if (thermal) {
                    EXPECT_TRUE(std::isfinite(w.temperatures()[i])) << "particle " << i;
                }
            }
            const khy::MpmWater::Body& b = w.bodies()[0];
            EXPECT_TRUE(finite3(b.deltaVelocity) && finite3(b.deltaAngularVelocity)) << "sorted " << sorted << ", thermal " << thermal;
        }
    if (g.device->gpuAssistedValidation()) {
        EXPECT_EQ(khy::VulkanDevice::validationErrors(), errorsBefore) << "GPU-assisted validation found an index outside a buffer (log above)";
    }
}
