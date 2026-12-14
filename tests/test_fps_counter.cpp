// khy::FpsCounter: the big frame-rate number (khy/FpsCounter.h).
#include "khy/FpsCounter.h"

#include <gtest/gtest.h>

#include <string>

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

// G804 r3: the phone's small readout goes in the strip outside the safe area at the top, where no HUD or touch control is.
TEST(FpsCounter, PhoneOverlaySitsBesideTheCutoutOutsideTheSafeArea) {
    // Upright 1080 x 2400, a 100 px cutout band at the top, the phone margin (27 px) elsewhere; "60 FPS" 90 x 36.
    khy::FpsSpot up = khy::fpsOverlaySpot(1080, 2400, 27, 100, 1026, 2273, 90, 36);
    EXPECT_FLOAT_EQ(up.scale, 1.0f);
    EXPECT_LE(up.y + 36.0f * up.scale, 100.0f);   // inside the band, above the safe area (KD's money card, CB's map)
    EXPECT_NEAR(up.x + 45.0f, 1080.0f * 0.25f, 1.0f); // a quarter across: clear of a cutout in the middle
    EXPECT_GE(up.x, 27.0f);
    // On its side 2400 x 1080, the cutout band (100 px) on the left, 27 px margin top and bottom (r4: in the top strip
    // the text sat on CB's map, 8 dp from the top left).
    khy::FpsSpot side = khy::fpsOverlaySpot(2400, 1080, 100, 27, 2273, 1026, 90, 36);
    EXPECT_LE(side.x + 90.0f * side.scale, 100.0f); // inside the band, left of the safe area: no HUD there
    EXPECT_GE(36.0f * side.scale, 10.0f);           // still readable
    EXPECT_NEAR(side.y + 36.0f * side.scale, 1053.0f, 1.0f); // the band's bottom end: the corner, on the safe bottom
    // No strip at the top at all (fullscreen sideways): still in the band.
    khy::FpsSpot flat = khy::fpsOverlaySpot(2400, 1080, 100, 0, 2300, 1080, 90, 36);
    EXPECT_LE(flat.x + 90.0f * flat.scale, 100.0f);
    EXPECT_NEAR(flat.y + 36.0f * flat.scale, 1080.0f, 1.0f);
    // The cutout on the right: inside the right band.
    khy::FpsSpot other = khy::fpsOverlaySpot(2400, 1080, 27, 27, 2273, 1026, 90, 36);
    EXPECT_GE(other.x, 2300.0f);
    EXPECT_LE(other.x + 90.0f * other.scale, 2400.0f);
    EXPECT_NEAR(other.y + 36.0f * other.scale, 1053.0f, 1.0f);
    // No safe area at all (a desktop preview): the smallest size at the top, on the screen.
    khy::FpsSpot pc = khy::fpsOverlaySpot(1920, 1080, 0, 0, 1920, 1080, 90, 36);
    EXPECT_GE(pc.x, 0.0f);
    EXPECT_FLOAT_EQ(pc.y, 0.0f);
    // An empty safe area is the whole screen, the same as the desktop above.
    khy::FpsSpot none = khy::fpsOverlaySpot(1920, 1080, 0, 0, 0, 0, 90, 36);
    EXPECT_FLOAT_EQ(none.x, pc.x);
    EXPECT_FLOAT_EQ(none.y, pc.y);
}

// G804: the log says whether the readout is on and why, so a phone proof run shows it.
TEST(FpsCounter, TheLogLineSaysOnOrOffAndWhy) {
    const std::string phoneTest = khy::fpsReadoutLine(1, -1, 1, /*phone=*/true, /*devTools=*/true, /*small=*/true);
    EXPECT_EQ(phoneTest, "frame-rate readout on (small overlay): settings graphics.fpsCounter 1; phone test build (developer tools): starts on");
    const std::string phoneRelease = khy::fpsReadoutLine(0, -1, 0, true, false, true);
    EXPECT_EQ(phoneRelease, "frame-rate readout off: settings graphics.fpsCounter 0; phone release build (KHY_SHIPPING): starts off");
    const std::string forcedOff = khy::fpsReadoutLine(0, 0, 1, true, true, true);
    EXPECT_NE(forcedOff.find("readout off: KHY_FPS=0"), std::string::npos);
    const std::string desktop = khy::fpsReadoutLine(2, -1, 2, false, true, false);
    EXPECT_NE(desktop.find("on (box top left)"), std::string::npos);
    EXPECT_NE(desktop.find("desktop test build"), std::string::npos);
}
