// A minimised main window (code review R14): its surface is 0 x 0 on Windows, and a swapchain of that size ended the game.
#include <gtest/gtest.h>

#include "DrawSkip.h"

namespace {

TEST(DrawSkip, ASurfaceWithoutASizeIsNeverDrawn) {
    EXPECT_FALSE(khy::surfaceDrawable(0, 0));
    EXPECT_FALSE(khy::surfaceDrawable(1280, 0));
    EXPECT_FALSE(khy::surfaceDrawable(0, 720));
    EXPECT_TRUE(khy::surfaceDrawable(1, 1));
    // Not even for a screenshot, and also when the window does not say it is minimised (yet).
    EXPECT_TRUE(khy::skipDrawing(true, true, 0, 0));
    EXPECT_TRUE(khy::skipDrawing(false, false, 0, 0));
}

TEST(DrawSkip, AMinimisedWindowIsDrawnOnlyWhenThePictureIsWanted) {
    EXPECT_FALSE(khy::skipDrawing(false, false, 1280, 720));
    EXPECT_TRUE(khy::skipDrawing(true, false, 1280, 720));
    EXPECT_FALSE(khy::skipDrawing(true, true, 1280, 720)) << "a video or screenshot of a minimised window (Linux keeps its size)";
}

TEST(DrawSkip, TheLoopDoesNotSpinWhileNothingIsShown) {
    EXPECT_EQ(khy::loopLimit(0.0f, true), 60.0f);
    EXPECT_EQ(khy::loopLimit(240.0f, true), 60.0f);
    EXPECT_EQ(khy::loopLimit(15.0f, true), 15.0f) << "the player's background cap still wins";
    EXPECT_EQ(khy::loopLimit(0.0f, false), 0.0f);
    EXPECT_EQ(khy::loopLimit(240.0f, false), 240.0f);
}

} // namespace
