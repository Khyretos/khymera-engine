#include "khy/Parse.h"

#include <gtest/gtest.h>

TEST(Parse, IntsReadTheNumberAtTheStart) {
    EXPECT_EQ(khy::toInt("42"), 42);
    EXPECT_EQ(khy::toInt("  -7"), -7);
    EXPECT_EQ(khy::toInt("+5"), 5);
    EXPECT_EQ(khy::toInt("12px"), 12);
}

TEST(Parse, NotANumberGivesTheFallback) {
    EXPECT_EQ(khy::toInt("px", 9), 9);
    EXPECT_EQ(khy::toInt("", 3), 3);
    EXPECT_EQ(khy::toInt(nullptr, 4), 4);
    EXPECT_EQ(khy::toInt("99999999999", 2), 2); // out of range is not a number either
    EXPECT_FLOAT_EQ(khy::toFloat(nullptr, 1.5f), 1.5f);
}

TEST(Parse, FloatsAndLongs) {
    EXPECT_FLOAT_EQ(khy::toFloat("2.5"), 2.5f);
    EXPECT_FLOAT_EQ(khy::toFloat("-1e2"), -100.0f);
    EXPECT_FLOAT_EQ(khy::toFloat(".5"), 0.5f);
    EXPECT_DOUBLE_EQ(khy::toDouble("0.125"), 0.125);
    EXPECT_EQ(khy::toInt64("5000000000"), 5000000000LL);
}
