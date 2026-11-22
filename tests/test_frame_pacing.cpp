// kke::framePacing (task 148d): what the screen showed under vsync, from the CPU's frame intervals.
#include "kke/FramePacing.h"

#include <gtest/gtest.h>

#include <vector>

namespace {
constexpr float kHz = 60.0f;
constexpr float kPeriod = 1000.0f / 60.0f;
} // namespace

TEST(FramePacing, AQueueRunningAheadMissesNothing) {
    // The night street on soucouyant (task 148c trace B): a 14 ms GPU runs ahead, the CPU sees 13.8 then 19.5.
    std::vector<float> ms;
    ms.reserve(static_cast<size_t>(120));
    for (int i = 0; i < 120; ++i) ms.push_back(i % 8 == 3 ? 13.8f : i % 8 == 4 ? 2.0f * kPeriod - 13.8f : kPeriod);
    const kke::FramePacing p = kke::framePacing(ms, kHz);
    EXPECT_EQ(p.frames, 120);
    EXPECT_EQ(p.missed, 0);
    EXPECT_LT(p.shownP95Ms, kPeriod + 0.1f);
}

TEST(FramePacing, ARealMissIsCountedAndKeptInThePairedP95) {
    std::vector<float> ms(120, kPeriod);
    for (int i = 10; i < 120; i += 10) ms[static_cast<size_t>(i)] = 2.0f * kPeriod; // 11 frames shown twice
    const kke::FramePacing p = kke::framePacing(ms, kHz);
    EXPECT_EQ(p.missed, 11);
    EXPECT_NEAR(p.shownP95Ms, 2.0f * kPeriod, 0.01f); // 11 of 120 pictures stayed two refreshes
}

TEST(FramePacing, UnknownRefreshFallsBackToTheIntervals) {
    const kke::FramePacing p = kke::framePacing({ 20.0f, 20.0f, 20.0f }, 0.0f);
    EXPECT_EQ(p.missed, 0);
    EXPECT_FLOAT_EQ(p.shownP95Ms, 20.0f);
}

TEST(FramePacing, NoFramesIsEmpty) {
    const kke::FramePacing p = kke::framePacing({}, kHz);
    EXPECT_EQ(p.frames, 0);
    EXPECT_EQ(p.missed, 0);
}
