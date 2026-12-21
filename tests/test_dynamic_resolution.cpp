// Dynamic resolution (task 148b): the picture shrinks when the GPU runs long and grows back when there is room.
#include "khy/DynamicResolution.h"

#include <gtest/gtest.h>

using khy::DynamicResolution;

namespace {
// Feeds `frames` frames whose GPU cost is `costAtFull` ms at scale 1 (cost follows the pixels: scale squared).
void run(DynamicResolution& d, double costAtFull, int frames) {
    for (int i = 0; i < frames; ++i) d.frame(costAtFull * double(d.scale()) * double(d.scale()));
}
} // namespace

TEST(DynamicResolution, StaysFullWhenTheFrameFits) {
    DynamicResolution d;
    run(d, 10.0, 300);
    EXPECT_FLOAT_EQ(d.scale(), 1.0f);
}

TEST(DynamicResolution, ShrinksUntilTheFrameFitsAndStopsThere) {
    DynamicResolution d;
    run(d, 19.0, 600); // a 19 ms scene at 60 Hz
    EXPECT_LT(d.scale(), 1.0f);
    EXPECT_GT(d.scale(), 0.6f);
    const double now = 19.0 * double(d.scale()) * double(d.scale());
    EXPECT_LT(now, d.budgetMs() * 0.93) << "the slow end is inside the budget";
    const float settled = d.scale();
    run(d, 19.0, 600);
    EXPECT_NEAR(d.scale(), settled, 0.051f) << "it does not keep swinging";
}

TEST(DynamicResolution, NeverGoesBelowTheFloorOrAboveThePlayersScale) {
    DynamicResolution d;
    run(d, 100.0, 2000); // hopeless scene
    EXPECT_FLOAT_EQ(d.scale(), 0.6f);
    DynamicResolution::Settings s;
    s.maxScale = 0.8f;
    DynamicResolution capped(s);
    run(capped, 3.0, 600);
    EXPECT_FLOAT_EQ(capped.scale(), 0.8f);
}

TEST(DynamicResolution, GrowsBackWhenTheSceneGetsLighter) {
    DynamicResolution d;
    run(d, 22.0, 600);
    const float small = d.scale();
    ASSERT_LT(small, 0.9f);
    run(d, 8.0, 1200);
    EXPECT_GT(d.scale(), small);
    EXPECT_FLOAT_EQ(d.scale(), 1.0f);
}

TEST(DynamicResolution, OneSlowFrameDoesNotMoveIt) {
    DynamicResolution d;
    for (int i = 0; i < 300; ++i) d.frame(i % 30 == 0 ? 40.0 : 9.0); // a spike a window, the rest is easy
    EXPECT_FLOAT_EQ(d.scale(), 1.0f);
}

TEST(DynamicResolution, IgnoresFramesWithoutTiming) {
    DynamicResolution d;
    for (int i = 0; i < 200; ++i) d.frame(-1.0);
    EXPECT_FLOAT_EQ(d.scale(), 1.0f);
}
