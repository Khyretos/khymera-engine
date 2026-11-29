#include "khy/Steps.h"

#include <gtest/gtest.h>

#include <vector>

namespace {
std::vector<float> collect(const khy::StepRange<float>& range) {
    std::vector<float> out;
    for (float v : range) out.push_back(v);
    return out;
}
} // namespace

TEST(Steps, CountsUpIncludingTheEnd) {
    const std::vector<float> got = collect(khy::steps(0.0f, 1.0f, 0.25f));
    ASSERT_EQ(got.size(), 5u);
    EXPECT_FLOAT_EQ(got.front(), 0.0f);
    EXPECT_FLOAT_EQ(got.back(), 1.0f);
}

TEST(Steps, BelowLeavesTheEndOut) {
    EXPECT_EQ(collect(khy::stepsBelow(0.0f, 1.0f, 0.25f)).size(), 4u);
}

TEST(Steps, NegativeStepCountsDown) {
    const std::vector<float> got = collect(khy::steps(1.0f, 0.0f, -0.5f));
    ASSERT_EQ(got.size(), 3u);
    EXPECT_FLOAT_EQ(got[1], 0.5f);
}

TEST(Steps, ZeroStepOrEmptyRangeGivesNothing) {
    EXPECT_TRUE(collect(khy::steps(0.0f, 1.0f, 0.0f)).empty());
    EXPECT_TRUE(collect(khy::steps(2.0f, 1.0f, 0.5f)).empty());
}
