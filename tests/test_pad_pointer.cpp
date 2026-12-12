// The pointer a controller's stick moves (khy/PadPointer.h, task 230: the in-game code and graph editors on a pad).
#include "khy/PadPointer.h"

#include <gtest/gtest.h>

using khy::PadPointer;

TEST(PadPointer, ARestingStickLeavesItAndATiltMovesItThatWay) {
    PadPointer p;
    p.stick = { 0.1f, -0.1f }; // inside the dead zone
    EXPECT_FALSE(p.step(0.1f, { 1000.0f, 600.0f }));
    EXPECT_LT(p.at.x, 0.0f) << "not placed until it is pushed";
    p.stick = { 1.0f, 0.0f };
    ASSERT_TRUE(p.step(0.1f, { 1000.0f, 600.0f }));
    EXPECT_FLOAT_EQ(p.at.x, 500.0f + 90.0f); // starts in the middle, full tilt 900 points a second
    EXPECT_FLOAT_EQ(p.at.y, 300.0f);
    p.stick = { 0.0f, 1.0f }; // down is down
    p.step(0.1f, { 1000.0f, 600.0f });
    EXPECT_FLOAT_EQ(p.at.y, 390.0f);
}

TEST(PadPointer, SmallTiltsAimAndItStaysOnTheScreen) {
    // Half way past the dead zone pushes a quarter as fast: fine aiming near the middle.
    const glm::vec2 half = PadPointer::push({ 0.18f + 0.41f, 0.0f }, 0.18f);
    EXPECT_NEAR(half.x, 0.25f, 0.01f);
    EXPECT_EQ(PadPointer::push({ 0.0f, 0.0f }, 0.18f), glm::vec2(0.0f));
    PadPointer p;
    p.at = { 990.0f, 5.0f };
    p.stick = { 1.0f, -1.0f };
    p.step(1.0f, { 1000.0f, 600.0f });
    EXPECT_FLOAT_EQ(p.at.x, 999.0f);
    EXPECT_FLOAT_EQ(p.at.y, 0.0f);
}
