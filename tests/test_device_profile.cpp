#include "TestEnv.h"
#include "khy/CrashGuard.h"
#include "khy/DeviceProfile.h"
#include "khy/HardwareTarget.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using namespace khy;

namespace {
fs::path freshDir(const char* name) {
    const fs::path d = khy_test::tempRoot() / name;
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}
void touch(const fs::path& p, const char* text = "{}") { std::ofstream(p) << text; }
} // namespace

TEST(DeviceProfile, TiersAndHeader) {
    EXPECT_EQ(deviceTier("android"), DeviceTier::Mobile);
    EXPECT_EQ(deviceTier("software-gpu"), DeviceTier::Weak);
    EXPECT_EQ(deviceTier("desktop"), DeviceTier::Desktop);
    DeviceInfo i;
    i.gpu = "Adreno (TM) 730";
    i.cores = 8;
    i.ramMb = 7900;
    i.targetLabel = "Android phone/tablet";
    EXPECT_EQ(deviceHeaderText(i), "Your device: Adreno (TM) 730 | 8 cores | 8 GB RAM | profile: Android phone/tablet");
    EXPECT_FALSE(deviceProfileNote(DeviceTier::Mobile).empty());
    EXPECT_TRUE(deviceProfileNote(DeviceTier::Desktop).empty());
}

TEST(DeviceProfile, WarningsOnlyOnWeakDevicesAndOnlyForHeavyOptions) {
    EXPECT_TRUE(riskWarning("graphics.shadows", DeviceTier::Desktop, "RTX", true).empty());
    EXPECT_TRUE(riskWarning("graphics.brightness", DeviceTier::Mobile, "Adreno", true).empty());
    const std::string on = riskWarning("graphics.shadows", DeviceTier::Mobile, "Adreno (TM) 730", true);
    EXPECT_NE(on.find("Adreno (TM) 730"), std::string::npos);
    EXPECT_NE(on.find("own risk"), std::string::npos);
    EXPECT_NE(on.find("crash"), std::string::npos);
    EXPECT_NE(deviceProfileNote(DeviceTier::Mobile).find("--reset-settings"), std::string::npos);
    EXPECT_NE(riskWarning("graphics.shadows", DeviceTier::Mobile, "Adreno", false).find("Off by default"), std::string::npos);
}

TEST(DeviceProfile, MobileProfileIsCleanByDefault) {
    const EngineSettings s = settingsForTarget(*findHardwareTarget("android"));
    EXPECT_FALSE(s.graphics.shadows);
    EXPECT_FALSE(s.graphics.contactShadows);
    EXPECT_FALSE(s.graphics.bloom);
    EXPECT_FALSE(s.graphics.volumetricFog);
    EXPECT_FALSE(s.graphics.globalIllumination);
    EXPECT_FALSE(s.graphics.smaa); // 2x MSAA is the phone's edge smoothing; SMAA is three more full-screen passes
    EXPECT_EQ(s.graphics.cloudVolume, 0.0f); // volumetric clouds were 14.9 ms of the phone's CB frame
    EXPECT_GT(s.performance.pixelBudgetMpx, 0.0f); // the 3D view is capped (720p), whatever the panel
    EXPECT_TRUE(settingsForTarget(*findHardwareTarget("desktop")).graphics.contactShadows);
}

TEST(CrashGuard, ThirdBadStartInARowMovesTheSettingsAside) {
    const fs::path d = freshDir("khy_crashguard_loop");
    touch(d / "settings.json", R"({"graphics":{"msaa":8}})");
    EXPECT_FALSE(crashguard::onStart(d, false).safeMode); // start 1, then it crashes (the lock stays)
    EXPECT_FALSE(crashguard::onStart(d, false).safeMode); // start 2 (1 bad start before)
    const auto third = crashguard::onStart(d, false);     // start 3 (2 bad starts before)
    EXPECT_FALSE(third.safeMode);
    const auto fourth = crashguard::onStart(d, false);
    EXPECT_TRUE(fourth.safeMode);
    EXPECT_FALSE(fs::exists(d / "settings.json"));
    EXPECT_TRUE(fs::exists(d / "settings.json.backup"));
    EXPECT_FALSE(fourth.message.empty());
    EXPECT_FALSE(crashguard::onStart(d, false).safeMode); // the counter started again
}

TEST(CrashGuard, AStableRunClearsTheCount) {
    const fs::path d = freshDir("khy_crashguard_stable");
    touch(d / "settings.json");
    for (int i = 0; i < 10; ++i) {
        EXPECT_FALSE(crashguard::onStart(d, false).safeMode);
        crashguard::markStable(d); // each run was fine
    }
    EXPECT_TRUE(fs::exists(d / "settings.json"));
}

TEST(CrashGuard, ResetOnRequestKeepsABackup) {
    const fs::path d = freshDir("khy_crashguard_reset");
    touch(d / "settings.json");
    touch(d / "settings.yml");
    const auto r = crashguard::onStart(d, true);
    EXPECT_TRUE(r.resetAsked);
    EXPECT_EQ(r.movedAside.size(), 2u);
    EXPECT_FALSE(fs::exists(d / "settings.json"));
    EXPECT_TRUE(fs::exists(d / "settings.yml.backup"));
}

TEST(CrashGuard, AResetFileAsksForAReset) {
    const fs::path d = freshDir("khy_crashguard_file");
    EXPECT_FALSE(crashguard::resetAsked(d));
    touch(d / "reset-settings", "");
    EXPECT_TRUE(crashguard::resetAsked(d));
    EXPECT_FALSE(fs::exists(d / "reset-settings")); // used once
}

TEST(DeviceProfile, WordsGoThroughTheTranslatorAndKeepTheirParts) {
    const Translate dutch = [](const std::string& s) -> std::string {
        if (s == "Your device: %1") return "Jouw apparaat: %1";
        if (s == "%1 cores") return "%1 kernen";
        return s;
    };
    DeviceInfo i;
    i.gpu = "Adreno (TM) 730";
    i.cores = 8;
    EXPECT_EQ(deviceHeaderText(i, dutch), "Jouw apparaat: Adreno (TM) 730 | 8 kernen");
    const std::string w = riskWarning("graphics.bloom", DeviceTier::Mobile, "Adreno (TM) 730", true, dutch);
    EXPECT_NE(w.find("Adreno (TM) 730"), std::string::npos);
    EXPECT_NE(w.find("bloom blurs the whole picture"), std::string::npos); // no translation given for this cost: English stays
    EXPECT_EQ(w.find("%1"), std::string::npos);
    EXPECT_EQ(w.find("%2"), std::string::npos);
}
