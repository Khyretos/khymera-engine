// khy::FpsCounter: the big frame-rate number (khy/FpsCounter.h).
#include "khy/FpsCounter.h"

#include <gtest/gtest.h>

using khy::FpsCounter;

TEST(FpsCounter, ShowsNothingBeforeHalfASecond) {
    FpsCounter c;
    for (int i = 0; i < 20; ++i) c.frame(1.0f / 60.0f);
    EXPECT_EQ(c.fps(), 0.0f);
    for (int i = 0; i < 20; ++i) c.frame(1.0f / 60.0f);
    EXPECT_NEAR(c.fps(), 60.0f, 0.5f);
    EXPECT_EQ(c.fpsText(), "60");
    EXPECT_NEAR(c.ms(), 16.7f, 0.1f);
}

TEST(FpsCounter, RefreshesTwiceASecondNotEveryFrame) {
    FpsCounter c;
    for (int i = 0; i < 60; ++i) c.frame(1.0f / 60.0f);
    EXPECT_NEAR(c.fps(), 60.0f, 0.5f);
    // Faster frames: the number holds until half a second has passed.
    for (int i = 0; i < 10; ++i) c.frame(1.0f / 144.0f);
    EXPECT_NEAR(c.fps(), 60.0f, 0.5f);
    for (int i = 0; i < 80; ++i) c.frame(1.0f / 144.0f);
    EXPECT_NEAR(c.fps(), 144.0f, 1.0f);
}

TEST(FpsCounter, LowRemembersAHitchForTwoSeconds) {
    FpsCounter c;
    for (int i = 0; i < 60; ++i) c.frame(1.0f / 60.0f);
    c.frame(0.1f); // one 100 ms hitch
    for (int i = 0; i < 40; ++i) c.frame(1.0f / 60.0f);
    EXPECT_NEAR(c.lowFps(), 10.0f, 0.1f);
    EXPECT_EQ(c.detailText().substr(c.detailText().size() - 6), "low 10");
    for (int i = 0; i < 150; ++i) c.frame(1.0f / 60.0f);
    EXPECT_NEAR(c.lowFps(), 60.0f, 0.5f);
}

TEST(FpsCounter, BandsAndModes) {
    EXPECT_EQ(FpsCounter::band(60.0f), FpsCounter::Band::Good);
    EXPECT_EQ(FpsCounter::band(59.6f), FpsCounter::Band::Good);
    EXPECT_EQ(FpsCounter::band(45.0f), FpsCounter::Band::Fair);
    EXPECT_EQ(FpsCounter::band(12.0f), FpsCounter::Band::Poor);
    EXPECT_EQ(FpsCounter::modeFrom(-3), FpsCounter::Mode::Off);
    EXPECT_EQ(FpsCounter::modeFrom(2), FpsCounter::Mode::Detail);
    EXPECT_EQ(FpsCounter::modeFrom(9), FpsCounter::Mode::Detail);
}

TEST(FpsCounter, IgnoresNonsenseFrames) {
    FpsCounter c;
    c.frame(0.0f);
    c.frame(-1.0f);
    for (int i = 0; i < 31; ++i) c.frame(1.0f / 60.0f);
    EXPECT_NEAR(c.fps(), 60.0f, 0.5f);
}

// A recording (KHY_SHOTS): the time a frame spent saving its picture is not the game's.
TEST(FpsCounter, LeavesFrameSavingOutOfTheNumber) {
    FpsCounter c;
    // A game at 160 frames a second; every second frame also saves a picture for 30 ms.
    const float game = 1.0f / 160.0f;
    for (int i = 0; i < 400; ++i) {
        const float saving = i % 2 == 0 ? 0.030f : 0.0f;
        c.frame(game + saving, saving);
    }
    EXPECT_NEAR(c.fps(), 160.0f, 1.0f);
    EXPECT_NEAR(c.ms(), 6.25f, 0.05f);
    EXPECT_NEAR(c.lowFps(), 160.0f, 1.0f); // a saved frame is not a hitch
    EXPECT_TRUE(c.saving());
    EXPECT_NEAR(c.withSavingFps(), 1.0f / (game + 0.015f), 0.5f); // 47: what the old readout showed
    EXPECT_EQ(c.noteText(), "47 with frame saving");
    EXPECT_EQ(c.fpsText(), "160");
}

TEST(FpsCounter, SaysNothingAboutSavingWhenNothingIsSaved) {
    FpsCounter c;
    for (int i = 0; i < 60; ++i) c.frame(1.0f / 60.0f);
    EXPECT_FALSE(c.saving());
    EXPECT_EQ(c.noteText(), "");
    EXPECT_FLOAT_EQ(c.withSavingFps(), c.fps());
    // The note goes half a second after the last saved picture.
    for (int i = 0; i < 40; ++i) c.frame(1.0f / 60.0f + 0.01f, 0.01f);
    EXPECT_TRUE(c.saving());
    for (int i = 0; i < 70; ++i) c.frame(1.0f / 60.0f);
    EXPECT_FALSE(c.saving());
}

TEST(FpsCounter, AHitchOfTheGameStillShowsWhileSaving) {
    FpsCounter c;
    for (int i = 0; i < 200; ++i) c.frame(1.0f / 100.0f + 0.02f, 0.02f);
    c.frame(0.05f + 0.02f, 0.02f); // the game itself took 50 ms
    for (int i = 0; i < 60; ++i) c.frame(1.0f / 100.0f + 0.02f, 0.02f);
    EXPECT_NEAR(c.lowFps(), 20.0f, 0.2f);
}

TEST(FpsCounter, SavingCannotSwallowAFrame) {
    FpsCounter c;
    // Two clocks read at different moments: the saving measured longer than the frame, or nonsense.
    for (int i = 0; i < 4000; ++i) c.frame(0.010f, 0.012f);
    EXPECT_GT(c.fps(), 0.0f);
    EXPECT_NEAR(c.ms(), 0.2f, 0.01f); // 2% of the frame stays
    FpsCounter d;
    for (int i = 0; i < 40; ++i) d.frame(1.0f / 60.0f, -1.0f);
    EXPECT_NEAR(d.fps(), 60.0f, 0.5f);
    EXPECT_FALSE(d.saving());
}
