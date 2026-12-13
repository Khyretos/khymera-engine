#include "TestEnv.h"
#include "khy/HardwareTarget.h"
#include "khy/Platform.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <SDL3/SDL.h>

using khy::HardwareTarget;
using khy::platform::DeviceHints;

namespace {

DeviceHints desktopPc() {
    DeviceHints h;
    h.os = "Linux";
    h.vendor = "Micro-Star International Co., Ltd.";
    h.productName = "MS-7C56";
    h.logicalCores = 16;
    h.systemRamMb = 32768;
    return h;
}

std::string chosen(const DeviceHints& h, const std::string& requested = {}, const std::string& buildDefault = {}) {
    return khy::chooseHardwareTarget(h, requested, buildDefault).target->name;
}

} // namespace

TEST(HardwareTarget, BuiltInTargetsExistAndTheirSettingsParse) {
    for (const char* name : { "desktop", "desktop-low", "software-gpu", "steam-deck", "handheld-pc", "android", "ios", "web" }) {
        const HardwareTarget* t = khy::findHardwareTarget(name);
        ASSERT_NE(t, nullptr) << name;
        // A typo in a built-in override would silently fall back to
        // desktop defaults, so parse each one strictly here.
        EXPECT_NO_THROW((void)khy::settingsFromJson(t->settings)) << name;
        EXPECT_GT(t->targetFps, 0.0f) << name;
        EXPECT_FALSE(t->displayName.empty()) << name;
    }
    EXPECT_EQ(khy::findHardwareTarget("no-such-target"), nullptr);
}

TEST(HardwareTarget, DesktopIsTheEngineDefaults) {
    EXPECT_EQ(khy::settingsForTarget(*khy::findHardwareTarget("desktop")), khy::EngineSettings{});
}

TEST(HardwareTarget, PresetsChangeWhatTheyClaim) {
    const khy::EngineSettings deck = khy::settingsForTarget(*khy::findHardwareTarget("steam-deck"));
    EXPECT_TRUE(deck.graphics.fullscreen);
    EXPECT_EQ(deck.graphics.msaa, 2);
    EXPECT_FLOAT_EQ(deck.graphics.frameRateLimit, 60.0f);
    EXPECT_FLOAT_EQ(deck.graphics.uiScale, 1.25f);

    const khy::EngineSettings phone = khy::settingsForTarget(*khy::findHardwareTarget("android"));
    EXPECT_FALSE(phone.graphics.shadows);
    EXPECT_FLOAT_EQ(phone.graphics.frameRateLimit, 60.0f); // 30 is the least a phone should reach, not the cap (Kees 8 Dec)
    // The mobile baseline: the 3D view at 720p (0.92 Mpx) whatever the panel, brought up with a plain bilinear upscale.
    EXPECT_FLOAT_EQ(phone.performance.pixelBudgetMpx, 0.93f);
    EXPECT_EQ(phone.graphics.upscaler, "bilinear");
    EXPECT_FLOAT_EQ(khy::settingsForTarget(*khy::findHardwareTarget("ios")).performance.pixelBudgetMpx, 0.93f);
    EXPECT_FLOAT_EQ(khy::settingsForTarget(*khy::findHardwareTarget("desktop")).performance.pixelBudgetMpx, 0.0f);
    // Lite shading: on for the phone, with both lookups left out (clouds and contact/ray shadows are off there).
    EXPECT_TRUE(phone.graphics.liteShading);
    EXPECT_EQ(khy::liteShadingBits(phone.graphics), 14u | 256u | 512u | 1024u | 2048u | 4096u); // plus decals and weather, the ground mist and the fog grid: off on the phone; lean surfaces and the lean sky on
    EXPECT_TRUE(khy::settingsForTarget(*khy::findHardwareTarget("ios")).graphics.liteShading);
    EXPECT_FALSE(khy::settingsForTarget(*khy::findHardwareTarget("desktop")).graphics.liteShading);

    const khy::EngineSettings low = khy::settingsForTarget(*khy::findHardwareTarget("desktop-low"));
    EXPECT_EQ(low.graphics.msaa, 1);
    EXPECT_FALSE(low.graphics.shadows);
    // The Low preset (PF9): fewer pixels upscaled, a texture budget, closer LOD, dynamic resolution holding the frame rate.
    EXPECT_FLOAT_EQ(low.performance.renderScale, 0.6f);
    EXPECT_TRUE(low.performance.dynamicResolution);
    EXPECT_FALSE(low.graphics.bloom);
    EXPECT_FALSE(low.graphics.contactShadows);
    EXPECT_EQ(low.graphics.textureMemoryMb, 768);
    EXPECT_LT(low.graphics.lodBias, khy::EngineSettings{}.graphics.lodBias);
    // Keys a preset leaves out keep the engine defaults.
    EXPECT_EQ(low.controls.keyBindings, khy::EngineSettings{}.controls.keyBindings);

    // Smaller shadow maps where memory is tight (2048 x 2048 in all instead of 4096).
    EXPECT_EQ(low.graphics.shadowResolution, 1024);
    EXPECT_EQ(phone.graphics.shadowResolution, 1024);
    EXPECT_EQ(deck.graphics.shadowResolution, 1024);
    EXPECT_EQ(khy::settingsForTarget(*khy::findHardwareTarget("handheld-pc")).graphics.shadowResolution, 1024);
    EXPECT_EQ(khy::settingsForTarget(*khy::findHardwareTarget("ios")).graphics.shadowResolution, 1024);
}

TEST(HardwareTarget, RecognisesDevices) {
    EXPECT_EQ(chosen(desktopPc()), "desktop");

    DeviceHints deck = desktopPc();
    deck.vendor = "Valve";
    deck.productName = "Jupiter";
    deck.logicalCores = 8;
    deck.systemRamMb = 15000;
    EXPECT_EQ(chosen(deck), "steam-deck");
    deck.productName = "Galileo"; // OLED
    EXPECT_EQ(chosen(deck), "steam-deck");

    DeviceHints gameMode = desktopPc();
    gameMode.steamDeckMode = true;
    EXPECT_EQ(chosen(gameMode), "steam-deck");

    DeviceHints ally = desktopPc();
    ally.vendor = "ASUSTeK COMPUTER INC.";
    ally.productName = "ROG Ally RC71L_RC71L";
    EXPECT_EQ(chosen(ally), "handheld-pc");

    DeviceHints phone;
    phone.os = "Android";
    phone.logicalCores = 8;
    phone.systemRamMb = 8000;
    EXPECT_EQ(chosen(phone), "android");
    phone.os = "iOS";
    EXPECT_EQ(chosen(phone), "ios");

    DeviceHints browser; // SDL_GetPlatform() in a web build
    browser.os = "Emscripten";
    browser.logicalCores = 8;
    EXPECT_EQ(chosen(browser), "web");

    DeviceHints oldLaptop = desktopPc();
    oldLaptop.logicalCores = 2;
    EXPECT_EQ(chosen(oldLaptop), "desktop-low");
    oldLaptop.logicalCores = 4;
    oldLaptop.systemRamMb = 4096;
    EXPECT_EQ(chosen(oldLaptop), "desktop-low");

    // Unknown numbers (a backend that can't tell) are not "low-end".
    DeviceHints unknown;
    EXPECT_EQ(chosen(unknown), "desktop");
}

TEST(HardwareTarget, ACpuOnlyVulkanDeviceGetsTheSoftwareTarget) {
    // A PC whose graphics chip has no Vulkan driver renders through Mesa
    // lavapipe on the CPU: the automatic choices move to software-gpu.
    for (const char* automatic : { "desktop", "desktop-low" }) {
        DeviceHints pc = desktopPc();
        if (std::string(automatic) == "desktop-low") pc.logicalCores = 2;
        const khy::TargetChoice c = khy::chooseHardwareTarget(pc);
        ASSERT_EQ(c.target->name, automatic);
        const khy::TargetChoice soft = khy::refineForSoftwareGpu(c, true, "llvmpipe (LLVM 15.0.7, 256 bits)");
        EXPECT_EQ(soft.target->name, "software-gpu") << automatic;
        EXPECT_NE(soft.reason.find("llvmpipe"), std::string::npos);
        EXPECT_EQ(khy::refineForSoftwareGpu(c, false, "AMD Radeon").target->name, automatic);
    }
    // Asked-for targets and recognised devices stay as they are.
    EXPECT_EQ(khy::refineForSoftwareGpu(khy::chooseHardwareTarget(desktopPc(), "desktop"), true, "llvmpipe").target->name, "desktop");
    EXPECT_EQ(khy::refineForSoftwareGpu(khy::chooseHardwareTarget(desktopPc(), {}, "steam-deck"), true, "llvmpipe").target->name, "steam-deck");
    DeviceHints deck = desktopPc();
    deck.steamDeckMode = true;
    EXPECT_EQ(khy::refineForSoftwareGpu(khy::chooseHardwareTarget(deck), true, "llvmpipe").target->name, "steam-deck");

    // Measured on 4 cores with lavapipe: shadows and resolution are what a CPU can save on.
    const khy::EngineSettings s = khy::settingsForTarget(*khy::findHardwareTarget("software-gpu"));
    EXPECT_EQ(s.graphics.msaa, 1);
    EXPECT_FALSE(s.graphics.shadows);
    EXPECT_LT(s.performance.renderScale, 1.0f);
    EXPECT_EQ(s.graphics.frameRateLimit, 0.0f) << "a CPU-drawn game needs every frame it can get";
}

// Kees 8 Dec: the phone's recommendations for PCs with integrated graphics (the same cost: every pixel).
TEST(HardwareTarget, AnIntegratedGpuGetsThePhoneRecommendations) {
    const khy::TargetChoice pc = khy::chooseHardwareTarget(desktopPc());
    ASSERT_EQ(pc.target->name, "desktop");
    EXPECT_EQ(khy::refineForIntegratedGpu(pc, true, "AMD Radeon(TM) Graphics").target->name, "integrated-gpu");
    EXPECT_EQ(khy::refineForIntegratedGpu(pc, false, "Intel(R) HD Graphics 4600").target->name, "integrated-gpu");
    EXPECT_EQ(khy::refineForIntegratedGpu(pc, false, "NVIDIA GeForce RTX 4070").target->name, "desktop"); // a real card stays
    EXPECT_EQ(khy::refineForIntegratedGpu(khy::chooseHardwareTarget(desktopPc(), "desktop"), true, "Intel UHD").target->name, "desktop"); // asked for
    DeviceHints deck = desktopPc();
    deck.steamDeckMode = true;
    EXPECT_EQ(khy::refineForIntegratedGpu(khy::chooseHardwareTarget(deck), true, "AMD Custom GPU 0405").target->name, "steam-deck");
    const khy::EngineSettings s = khy::settingsForTarget(*khy::findHardwareTarget("integrated-gpu"));
    EXPECT_FLOAT_EQ(s.performance.pixelBudgetMpx, 0.93f);
    EXPECT_EQ(s.graphics.msaa, 1);
    EXPECT_TRUE(s.graphics.liteShading);
    EXPECT_FALSE(s.graphics.contactShadows);
    EXPECT_FALSE(s.graphics.bloom);
    EXPECT_FLOAT_EQ(s.graphics.frameRateLimit, 60.0f);
}

TEST(HardwareTarget, OverridesComeFirst) {
    DeviceHints deck = desktopPc();
    deck.steamDeckMode = true;
    EXPECT_EQ(chosen(deck, "desktop"), "desktop");            // KHY_TARGET wins
    EXPECT_EQ(chosen(desktopPc(), {}, "steam-deck"), "steam-deck"); // then the build preset
    EXPECT_EQ(chosen(desktopPc(), "android", "steam-deck"), "android");
    // Unknown names are ignored rather than trusted.
    EXPECT_EQ(chosen(deck, "nintendo-64"), "steam-deck");
    EXPECT_EQ(chosen(desktopPc(), {}, "typo"), "desktop");
    EXPECT_FALSE(khy::chooseHardwareTarget(deck, "desktop").reason.empty());
}

TEST(HardwareTarget, GamesAddAndTuneTargetsFromDataFiles) {
    const auto dir = khy_test::tempRoot() / "khy_test_hardware_target";
    std::filesystem::create_directories(dir);
    const auto file = dir / "targets.yml";
    {
        std::ofstream out(file);
        out << "targets:\n"
               "  - name: test-arcade-cabinet\n"
               "    displayName: Arcade cabinet\n"
               "    targetFps: 120\n"
               "    settings:\n"
               "      graphics: { fullscreen: true, msaa: 8 }\n"
               "  - name: steam-deck\n"
               "    targetFps: 40\n";
    }
    std::string error;
    EXPECT_EQ(khy::loadHardwareTargetsFile((dir / "targets.json").string(), &error), 2) << error; // .yml spelling found
    EXPECT_TRUE(error.empty()) << error;

    const HardwareTarget* cab = khy::findHardwareTarget("test-arcade-cabinet");
    ASSERT_NE(cab, nullptr);
    EXPECT_EQ(cab->displayName, "Arcade cabinet");
    EXPECT_FLOAT_EQ(cab->targetFps, 120.0f);
    EXPECT_EQ(khy::settingsForTarget(*cab).graphics.msaa, 8);

    // Tuning a built-in keeps what the file doesn't mention.
    const HardwareTarget* deck = khy::findHardwareTarget("steam-deck");
    ASSERT_NE(deck, nullptr);
    EXPECT_FLOAT_EQ(deck->targetFps, 40.0f);
    EXPECT_EQ(khy::settingsForTarget(*deck).graphics.msaa, 2);
    EXPECT_EQ(deck->displayName, "Steam Deck");

    // Put the built-in back for any later test in this process.
    HardwareTarget restored = *deck;
    restored.targetFps = 60.0f;
    khy::registerHardwareTarget(restored);

    EXPECT_EQ(khy::loadHardwareTargetsFile((dir / "missing.json").string(), &error), 0);
    std::filesystem::remove_all(dir);
}

TEST(HardwareTarget, SavedSettingsBeatTheTargetDefaults) {
    const khy::EngineSettings deck = khy::settingsForTarget(*khy::findHardwareTarget("steam-deck"));
    const khy::EngineSettings s = khy::settingsFromJson(R"({ "graphics": { "msaa": 8 } })", deck);
    EXPECT_EQ(s.graphics.msaa, 8);                // the player's choice
    EXPECT_FLOAT_EQ(s.graphics.uiScale, 1.25f);   // the device's default
    std::string error;
    EXPECT_EQ(khy::loadSettingsFile("no/such/settings.json", &error, deck), deck);
}

TEST(Platform, DesktopBackendAnswers) {
    EXPECT_STREQ(khy::platform::backendName(), "desktop");
    EXPECT_GE(khy::platform::usableCpuCount(), 1u);
    EXPECT_FALSE(khy::platform::hostName().empty());

    std::vector<uint8_t> a(32), b(32);
    ASSERT_TRUE(khy::platform::secureRandom(a.data(), a.size()));
    ASSERT_TRUE(khy::platform::secureRandom(b.data(), b.size()));
    EXPECT_NE(a, b);

    void* p = khy::platform::alignedAlloc(100, 64);
    ASSERT_NE(p, nullptr);
    EXPECT_EQ(reinterpret_cast<uintptr_t>(p) % 64, 0u);
    khy::platform::alignedFree(p);

    const DeviceHints h = khy::platform::deviceHints();
    EXPECT_FALSE(h.os.empty());
}

TEST(HardwareTarget, ACgroupLimitIsReadAsCoresAndMegabytes) {
    // What a constrained test run sets (tools/benchmarks/constrained.sh) has to look like a weak device.
    EXPECT_EQ(khy::platform::cgroupCpuLimit("max 100000"), 0u);
    EXPECT_EQ(khy::platform::cgroupCpuLimit(""), 0u);
    EXPECT_EQ(khy::platform::cgroupCpuLimit("200000 100000"), 2u);
    EXPECT_EQ(khy::platform::cgroupCpuLimit("150000 100000"), 2u);
    EXPECT_EQ(khy::platform::cgroupCpuLimit("50000 100000"), 1u);
    EXPECT_EQ(khy::platform::cgroupMemoryLimitMb("max"), 0);
    EXPECT_EQ(khy::platform::cgroupMemoryLimitMb(""), 0);
    EXPECT_EQ(khy::platform::cgroupMemoryLimitMb("4294967296"), 4096);
    EXPECT_EQ(khy::platform::cgroupMemoryLimitMb("9223372036854771712"), 0x7fffffff); // the "no limit" number of old kernels
    // And the constrained numbers pick Low.
    DeviceHints h = desktopPc();
    h.logicalCores = khy::platform::cgroupCpuLimit("200000 100000");
    EXPECT_EQ(chosen(h), "desktop-low");
    h = desktopPc();
    h.systemRamMb = khy::platform::cgroupMemoryLimitMb("4294967296");
    EXPECT_EQ(chosen(h), "desktop-low");
}
