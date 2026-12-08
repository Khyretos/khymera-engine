#include "khy/ResourceGovernor.h"

#include <gtest/gtest.h>

TEST(ResourceGovernor, LeavesRoomByDefault) {
    khy::EngineSettings s;
    khy::ResourceBudget b = khy::computeBudget(s, 8);
    EXPECT_EQ(b.workerThreads, 4);
    EXPECT_FALSE(b.useEverything);
    EXPECT_FLOAT_EQ(b.frameRateLimit, 0.0f);     // vsync paces it
    EXPECT_FLOAT_EQ(b.backgroundFrameRate, 15.0f);
    EXPECT_EQ(khy::computeBudget(s, 1).workerThreads, 1); // the 1-core floor still runs
    EXPECT_EQ(khy::computeBudget(s, 64).workerThreads, 8);
}

TEST(ResourceGovernor, CapsUnsyncedFrames) {
    khy::EngineSettings s;
    s.graphics.vsync = false;
    EXPECT_FLOAT_EQ(khy::computeBudget(s, 4).frameRateLimit, 144.0f);
    s.graphics.frameRateLimit = 60.0f; // the player's own cap wins
    EXPECT_FLOAT_EQ(khy::computeBudget(s, 4).frameRateLimit, 60.0f);
}

TEST(ResourceGovernor, UseEverythingTakesEverything) {
    khy::EngineSettings s;
    s.graphics.vsync = false;
    s.performance.useEverything = true;
    khy::ResourceBudget b = khy::computeBudget(s, 12);
    EXPECT_EQ(b.workerThreads, 12);
    EXPECT_FLOAT_EQ(b.frameRateLimit, 0.0f);
    EXPECT_FLOAT_EQ(b.backgroundFrameRate, 0.0f);
}

TEST(ResourceGovernor, ExplicitThreadCountWins) {
    khy::EngineSettings s;
    s.performance.workerThreads = 3;
    EXPECT_EQ(khy::computeBudget(s, 16).workerThreads, 3);
    s.performance.workerThreads = 500;
    s.sanitize();
    EXPECT_EQ(khy::computeBudget(s, 2).workerThreads, 4); // at most 2x the cores
}

TEST(ResourceGovernor, SettingsRoundTripAndSanitize) {
    khy::EngineSettings s;
    s.performance.useEverything = true;
    s.performance.workerThreads = 6;
    s.performance.renderScale = 0.75f;
    s.performance.backgroundFrameRate = 30.0f;
    EXPECT_EQ(khy::settingsFromJson(khy::settingsToJson(s)), s);
    khy::EngineSettings bad = khy::settingsFromJson(R"({"performance": {"renderScale": 0.1, "backgroundFrameRate": 1}})");
    EXPECT_FLOAT_EQ(bad.performance.renderScale, 0.4f);
    EXPECT_FLOAT_EQ(bad.performance.backgroundFrameRate, 5.0f);
    EXPECT_GE(khy::usableCpuCount(), 1u);
}

// The mobile baseline is 720p: 0.92 Mpx whatever the panel.
TEST(ResourceGovernor, ThePixelBudgetCapsThePictureWhateverThePanel) {
    EXPECT_FLOAT_EQ(khy::scaleForPixelBudget(1.0f, 0.0f, 1440, 3200), 1.0f); // 0 = no cap
    const float s = khy::scaleForPixelBudget(1.0f, 0.93f, 1440, 3200);       // the Xiaomi's panel: 4.6 Mpx
    EXPECT_NEAR(1440 * s * 3200 * s, 0.93e6, 0.01e6);
    EXPECT_NEAR(s, 0.4495f, 0.005f);
    EXPECT_FLOAT_EQ(khy::scaleForPixelBudget(1.0f, 0.93f, 1280, 720), 1.0f); // a 720p panel is not scaled
    EXPECT_FLOAT_EQ(khy::scaleForPixelBudget(0.5f, 0.93f, 1280, 720), 0.5f); // the requested scale still applies when smaller
    EXPECT_FLOAT_EQ(khy::scaleForPixelBudget(1.0f, 0.93f, 7680, 4320), 0.4f); // never below the clamp
    khy::EngineSettings d;
    d.performance.pixelBudgetMpx = 0.93f;
    EXPECT_EQ(khy::settingsFromJson(khy::settingsToJson(d)), d);
    EXPECT_FLOAT_EQ(khy::computeBudget(d, 4).pixelBudgetMpx, 0.93f);
    EXPECT_FLOAT_EQ(khy::settingsFromJson(R"({"performance": {"pixelBudgetMpx": -3}})").performance.pixelBudgetMpx, 0.0f);
}
