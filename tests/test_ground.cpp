// The ground under placed pieces (khy/Ground.h, task 162b).
#include "khy/Ground.h"

#include <gtest/gtest.h>

#include <cmath>

using namespace khy;

namespace {
// One step of a 32-bit float depth buffer (0 near, 1 far) at distance d, in metres.
float depthStep(float d, float nearPlane) {
    // depth(d) = 1 - n/d (far plane at infinity is close enough); the float step below 1 is 2^-24.
    return std::ldexp(1.0f, -24) * d * d / nearPlane;
}
} // namespace

TEST(Ground, NearThePlayerTheGapIsTheSmallOne) {
    EXPECT_FLOAT_EQ(groundGap(0.0f), kGroundGap);
    EXPECT_FLOAT_EQ(groundGap(10.0f), kGroundGap);
    EXPECT_FLOAT_EQ(groundGap(50.0f), kGroundGap);
    EXPECT_GE(kGroundGap, 0.01f); // Kees: "something like 0.01 unit below"
}

TEST(Ground, TheGapIsSeveralDepthStepsAtEveryDistance) {
    // Two faces closer than a few depth steps fight; the gap must stay clear of that.
    for (float d : { 1.0f, 20.0f, 60.0f, 110.0f, 250.0f, 600.0f })
        for (float n : { 0.05f, 0.1f, 0.5f }) EXPECT_GE(groundGap(d, n), 4.0f * depthStep(d, n)) << "at " << d << " m, near " << n;
}

TEST(Ground, FartherAwayNeedsMoreAndStaysSmall) {
    EXPECT_GT(groundGap(110.0f), groundGap(60.0f));
    EXPECT_NEAR(groundGap(110.0f), 0.058f, 0.003f); // the world builder's town seen from above
    EXPECT_LT(groundGap(150.0f), 0.15f);            // still under a curb's height
    EXPECT_GT(groundGap(110.0f, 0.05f), groundGap(110.0f, 0.1f)); // a closer near plane: coarser far away
}

TEST(Ground, TheTopGoesUnderThePieces) {
    EXPECT_FLOAT_EQ(groundTop(0.0f), -kGroundGap);
    EXPECT_FLOAT_EQ(groundTop(1.5f, 110.0f), 1.5f - groundGap(110.0f));
    EXPECT_LT(groundTop(0.0f, 300.0f), groundTop(0.0f, 30.0f));
}
