// G409 (CB carry walk, n108: a knee up to 141 mm into the crate held 0.14 m in front): a leg in the air turns back at the
// hip until its knee is out of the carried piece (games/template/animation/CarryKnees.h).

#include "CarryKnees.h"

#include <gtest/gtest.h>

#include <cmath>

namespace {

// The body faces +Z, its hip 0.9 m up; a 0.4 m crate in front, its back face 0.24 m ahead, its bottom 0.55 m up.
const glm::vec3 kHip(0.1f, 0.9f, 0.0f);
const glm::vec3 kBack(1.0f, 0.0f, 0.0f); // up x facing
const glm::vec3 kHalf(0.2f);

glm::mat4 crate() {
    glm::mat4 b(1.0f);
    b[3] = glm::vec4(0.0f, 0.75f, 0.44f, 1.0f);
    return b;
}

// The knee of a 0.45 m thigh lifted `degrees` forward from straight down.
glm::vec3 kneeAt(float degrees) {
    const float a = glm::radians(degrees);
    return kHip + 0.45f * glm::vec3(0.0f, -std::cos(a), std::sin(a));
}

} // namespace

TEST(CarryKnees, AKneeLiftedIntoTheCrateTurnsBackUntilItIsOut) {
    const glm::vec3 knee = kneeAt(60.0f);
    ASSERT_GT(starter::carryKneeDepth(crate(), kHalf, knee, 0.0f), 0.05f) << "the knee is well inside to start with";
    const float turn = starter::carryKneeTurn(crate(), kHalf, kHip, knee, kBack, 0.05f, 45.0f);
    EXPECT_GT(turn, 1.0f);
    EXPECT_LT(turn, 45.0f);
    const glm::vec3 out = kHip + glm::angleAxis(glm::radians(turn), kBack) * (knee - kHip);
    EXPECT_FALSE(starter::carryThighIn(crate(), kHalf, kHip, out, 0.05f));
    EXPECT_LT(out.z, knee.z) << "back";
    EXPECT_LT(out.y, knee.y) << "and down";
    // A tenth of a degree less leaves it in: the least turn that does it.
    const glm::vec3 less = kHip + glm::angleAxis(glm::radians(turn - 0.15f), kBack) * (knee - kHip);
    EXPECT_TRUE(starter::carryThighIn(crate(), kHalf, kHip, less, 0.05f));
}

TEST(CarryKnees, AKneeClearOfThePieceIsLeftAlone) {
    EXPECT_EQ(starter::carryKneeTurn(crate(), kHalf, kHip, kneeAt(0.0f), kBack, 0.05f, 45.0f), 0.0f);
    EXPECT_EQ(starter::carryKneeTurn(crate(), kHalf, kHip, kneeAt(20.0f), kBack, 0.05f, 45.0f), 0.0f);
}

TEST(CarryKnees, TheTurnStopsAtItsMost) {
    EXPECT_FLOAT_EQ(starter::carryKneeTurn(crate(), kHalf, kHip, kneeAt(60.0f), kBack, 0.05f, 3.0f), 3.0f);
    EXPECT_EQ(starter::carryKneeTurn(crate(), kHalf, kHip, kneeAt(60.0f), kBack, 0.05f, 0.0f), 0.0f);
}

TEST(CarryKnees, ItComesInAtOnceAndEasesOut) {
    EXPECT_FLOAT_EQ(starter::carryKneeEase(0.0f, 12.0f, 1.0f / 60.0f, 0.08f), 12.0f);
    EXPECT_NEAR(starter::carryKneeEase(12.0f, 0.0f, 0.08f, 0.08f), 6.0f, 1e-4f) << "half after a half-life";
    EXPECT_FLOAT_EQ(starter::carryKneeEase(12.0f, 0.0f, 1.0f / 60.0f, 0.0f), 0.0f) << "no half-life: at once";
}
