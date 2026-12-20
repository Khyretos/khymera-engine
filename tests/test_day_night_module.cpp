// khy::DayNightModule's data: the game.json "dayNight" block (G247).
#include "khy/DayNight.h"
#include "khy/Sky.h"
#include "khy/modules/DayNightModule.h"
#include "khy/modules/AssetWarningModule.h"
#include "khy/modules/ThumbnailModule.h"
#include "khy/modules/VirtualInputModule.h"
#include "khy/modules/VoiceHudModule.h"

#include <gtest/gtest.h>

#include <string>

using khy::DayNightModule;

TEST(DayNightModule, ABlockSetsWhatItNamesAndKeepsTheRest) {
    DayNightModule::Options o;
    std::string err;
    ASSERT_TRUE(DayNightModule::parseOptions(R"({"hour": 17, "dayLength": 600, "cloudShadows": 0.2})", o, &err)) << err;
    EXPECT_FLOAT_EQ(o.hour, 17.0f);
    EXPECT_FLOAT_EQ(o.dayLength, 600.0f);
    EXPECT_FLOAT_EQ(o.cloudShadows, 0.2f);
    EXPECT_FLOAT_EQ(o.noon, 62.0f); // not named: the default
    EXPECT_FLOAT_EQ(o.clouds, 1.0f);
}

TEST(DayNightModule, ABadBlockIsRefusedWithTheReasonAndChangesNothing) {
    DayNightModule::Options o;
    o.hour = 5.0f;
    std::string err;
    EXPECT_FALSE(DayNightModule::parseOptions(R"({"hour": 30})", o, &err));
    EXPECT_NE(err.find("hour"), std::string::npos);
    EXPECT_FALSE(DayNightModule::parseOptions(R"({"dayLength": "long"})", o, &err));
    EXPECT_FALSE(DayNightModule::parseOptions("[1,2]", o, &err));
    EXPECT_FLOAT_EQ(o.hour, 5.0f);
}

TEST(DayNightModule, TheEditorsSavedTextReadsBackTheSame) {
    DayNightModule::Options o;
    o.hour = 21.5f;
    o.dayLength = 1234.0f;
    o.moonLight = 1.5f;
    o.clouds = 0.0f;
    o.cloudGlow = 0.75f;
    DayNightModule::Options back;
    std::string err;
    ASSERT_TRUE(DayNightModule::parseOptions(DayNightModule::optionsJson(o), back, &err)) << err;
    EXPECT_FLOAT_EQ(back.hour, 21.5f);
    EXPECT_FLOAT_EQ(back.dayLength, 1234.0f);
    EXPECT_FLOAT_EQ(back.moonLight, 1.5f);
    EXPECT_FLOAT_EQ(back.clouds, 0.0f);
    EXPECT_FLOAT_EQ(back.cloudGlow, 0.75f);
}

TEST(DayNightModule, TheOptionsStartTheClockAndTheClouds) {
    DayNightModule::Options o;
    o.hour = 22.0f;
    o.dayLength = 60.0f;
    khy::DayNight clock;
    khy::SkyLife life;
    DayNightModule::configure(o, clock, life);
    EXPECT_TRUE(clock.running);
    EXPECT_FLOAT_EQ(clock.hour, 22.0f);
    EXPECT_FLOAT_EQ(life.cloudVolume, 1.0f);
    EXPECT_FLOAT_EQ(life.cloudShadows, 0.4f);
    EXPECT_FALSE(clock.isDay()); // 22:00 is night
    clock.advance(30.0f);          // half a 60 s day: noon + 22 - 12 -> 10:00
    EXPECT_NEAR(clock.hour, 10.0f, 0.01f);
    EXPECT_TRUE(clock.isDay());
    // A live change keeps the hour the clock is at unless the start hour moved.
    o.dayLength = 120.0f;
    DayNightModule::configure(o, clock, life, true);
    EXPECT_NEAR(clock.hour, 10.0f, 0.01f);
    EXPECT_FLOAT_EQ(clock.dayLengthSeconds, 120.0f);
}

TEST(DayNightModule, KeepMoodIsReadAndWrittenBack) {
    khy::DayNightModule::Options o;
    EXPECT_EQ(o.keepMood, 0.0f) << "off unless the block asks";
    ASSERT_TRUE(khy::DayNightModule::parseOptions("{\"keepMood\": 1}", o));
    EXPECT_EQ(o.keepMood, 1.0f);
    khy::DayNightModule::Options back;
    ASSERT_TRUE(khy::DayNightModule::parseOptions(khy::DayNightModule::optionsJson(o), back));
    EXPECT_EQ(back.keepMood, 1.0f);
}

// Task 205 point 3: a module that only lights the scene or draws through RmlUi or ImGui runs on the GL tier (the day and
// night cycle, the missing-assets banner, the on-screen keyboard, the voice markers); one that stays out says what the
// game goes without, for the log's "GL tier: left out" line.
TEST(DayNightModule, ItAndTheUiOnlyModulesRunOnTheGlTierAndTheOnesLeftOutSayWhy) {
    EXPECT_TRUE(DayNightModule().drawsOnGlTier());
    EXPECT_TRUE(khy::AssetWarningModule().drawsOnGlTier());
    EXPECT_TRUE(khy::VirtualInputModule().drawsOnGlTier());
#if defined(KHY_ENABLE_VOICE) && KHY_ENABLE_VOICE && defined(KHY_ENABLE_JOLT) && KHY_ENABLE_JOLT // built only with voice and Jolt on (engine/CMakeLists.txt)
    EXPECT_TRUE(khy::VoiceHudModule().drawsOnGlTier());
#endif
    const khy::ThumbnailModule thumbs;
    EXPECT_FALSE(thumbs.drawsOnGlTier());
    EXPECT_NE(std::string(thumbs.glTierLoss()).find("picture"), std::string::npos);
    EXPECT_STREQ(DayNightModule().glTierLoss(), ""); // the default: nothing more than "needs the Vulkan renderer"
}
