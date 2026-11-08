// kke::FpsCounter: the big frame-rate number (kke/FpsCounter.h).
#include "kke/FpsCounter.h"

#include <gtest/gtest.h>

using kke::FpsCounter;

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
