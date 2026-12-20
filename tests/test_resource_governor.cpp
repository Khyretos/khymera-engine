#include "khy/ResourceGovernor.h"

#include "TestEnv.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <system_error>

TEST(ResourceGovernor, LeavesRoomByDefault) {
    khy::EngineSettings s;
    khy::ResourceBudget b = khy::computeBudget(s, 8);
    EXPECT_EQ(b.workerThreads, 4);
    EXPECT_FALSE(b.useEverything);
    EXPECT_FLOAT_EQ(b.frameRateLimit, 0.0f);     // vsync paces it
    EXPECT_FLOAT_EQ(b.backgroundFrameRate, 15.0f);
    EXPECT_EQ(khy::computeBudget(s, 1).workerThreads, 1); // the 1-core floor still runs
    EXPECT_EQ(khy::computeBudget(s, 64).workerThreads, 8);
    // Row 182: small machines keep one core free instead of half (4 cores: 3 workers, not 2); 5 cores and up as before.
    EXPECT_EQ(khy::computeBudget(s, 2).workerThreads, 1);
    EXPECT_EQ(khy::computeBudget(s, 3).workerThreads, 2);
    EXPECT_EQ(khy::computeBudget(s, 4).workerThreads, 3);
    EXPECT_EQ(khy::computeBudget(s, 6).workerThreads, 3);
    for (unsigned cores = 2; cores <= 64; ++cores) {
        const int w = khy::computeBudget(s, cores).workerThreads;
        EXPECT_LE(w, static_cast<int>(cores) - 1) << cores << " cores: one stays free";
        EXPECT_GE(w, khy::computeBudget(s, cores - 1).workerThreads) << cores << " cores: never fewer than with one core less";
    }
}

// Row 182 round 2: a step the main thread only waits for takes the core left free; the player's own count and the switch keep it.
TEST(ResourceGovernor, AStepTheMainThreadWaitsForTakesTheFreeCore) {
    khy::EngineSettings s;
    EXPECT_TRUE(s.performance.stepBorrowsCore);
    EXPECT_EQ(khy::computeBudget(s, 4).workerThreads, 3);
    EXPECT_EQ(khy::computeBudget(s, 4).stepThreads, 4);
    EXPECT_EQ(khy::computeBudget(s, 8).stepThreads, 5);
    EXPECT_EQ(khy::computeBudget(s, 2).stepThreads, 2);
    EXPECT_EQ(khy::computeBudget(s, 1).stepThreads, 1) << "one core: nothing to borrow";
    for (unsigned cores = 1; cores <= 64; ++cores) {
        const khy::ResourceBudget b = khy::computeBudget(s, cores);
        EXPECT_LE(b.stepThreads, static_cast<int>(cores)) << cores << " cores: never more than there are";
        EXPECT_GE(b.stepThreads, b.workerThreads) << cores << " cores";
        EXPECT_LE(b.stepThreads, b.workerThreads + 1) << cores << " cores: one core borrowed at most";
    }
    s.performance.useEverything = true;
    EXPECT_EQ(khy::computeBudget(s, 6).stepThreads, 6);
    s.performance.useEverything = false;
    s.performance.stepBorrowsCore = false;
    EXPECT_EQ(khy::computeBudget(s, 4).stepThreads, 3);
    s.performance.stepBorrowsCore = true;
    s.performance.workerThreads = 2;
    EXPECT_EQ(khy::computeBudget(s, 4).stepThreads, 2) << "the player's own count wins";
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
    s.performance.stepBorrowsCore = false;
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

// G686: the editor ran at about 55 fps with graphics.frameRateLimit 15 in settings.json ("frame cap 0"): only a game's
// SettingsModule applied the saved settings to the budget. The engine now builds the starting budget from the saved file
// (ApplicationVulkan, next to MSAA): the file's cap is the budget's cap, with vsync on or off.
TEST(ResourceGovernor, TheSavedFrameCapIsTheStartingBudgetsCap) {
    const std::filesystem::path file = khy_test::ownTemp("governor-cap") / "settings.json";
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file) << R"({ "graphics": { "frameRateLimit": 15, "vsync": true } })";
    khy::EngineSettings saved = khy::loadSettingsFile(file.string(), nullptr, khy::EngineSettings{});
    saved.sanitize();
    EXPECT_FLOAT_EQ(khy::computeBudget(saved, 4).frameRateLimit, 15.0f);
    saved.graphics.vsync = false;
    EXPECT_FLOAT_EQ(khy::computeBudget(saved, 4).frameRateLimit, 15.0f);
    std::error_code ec;
    std::filesystem::remove_all(file.parent_path(), ec);
}
