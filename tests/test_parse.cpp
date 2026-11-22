#include "kke/Parse.h"

#include <gtest/gtest.h>

TEST(Parse, IntsReadTheNumberAtTheStart) {
    EXPECT_EQ(kke::toInt("42"), 42);
    EXPECT_EQ(kke::toInt("  -7"), -7);
    EXPECT_EQ(kke::toInt("+5"), 5);
    EXPECT_EQ(kke::toInt("12px"), 12);
}

TEST(Parse, NotANumberGivesTheFallback) {
    EXPECT_EQ(kke::toInt("px", 9), 9);
    EXPECT_EQ(kke::toInt("", 3), 3);
    EXPECT_EQ(kke::toInt(nullptr, 4), 4);
    EXPECT_EQ(kke::toInt("99999999999", 2), 2); // out of range is not a number either
    EXPECT_FLOAT_EQ(kke::toFloat(nullptr, 1.5f), 1.5f);
}

TEST(Parse, FloatsAndLongs) {
    EXPECT_FLOAT_EQ(kke::toFloat("2.5"), 2.5f);
    EXPECT_FLOAT_EQ(kke::toFloat("-1e2"), -100.0f);
    EXPECT_FLOAT_EQ(kke::toFloat(".5"), 0.5f);
    EXPECT_DOUBLE_EQ(kke::toDouble("0.125"), 0.125);
    EXPECT_EQ(kke::toInt64("5000000000"), 5000000000LL);
}
