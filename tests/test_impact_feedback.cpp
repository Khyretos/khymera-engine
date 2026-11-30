// Impact feedback (khy/ImpactFeedback.h): the amounts grow with force, a tap gets no hit-stop, the player's scales
// turn them down, an unknown kind falls back to blunt and a game's own kind is used.
#include "khy/ImpactFeedback.h"

#include <gtest/gtest.h>

#include <cmath>

TEST(ImpactFeedback, AHarderHitShakesMoreAndStopsLonger) {
    khy::ImpactFeedback f;
    const auto soft = f.hit("blunt", 0.4f), hard = f.hit("blunt", 1.0f);
    EXPECT_GT(hard.shake, soft.shake);
    EXPECT_GT(hard.hitStop, soft.hitStop);
    EXPECT_GT(hard.lines, soft.lines);
    EXPECT_LE(hard.shake, 1.0f);
}

TEST(ImpactFeedback, ATapGetsNoHitStop) {
    khy::ImpactFeedback f;
    EXPECT_EQ(f.hit("blunt", 0.1f).hitStop, 0.0f);
    EXPECT_GT(f.hit("blunt", 0.1f).shake, 0.0f);
}

TEST(ImpactFeedback, ScalesTurnItDownAndBadForceIsClamped) {
    khy::ImpactFeedback f;
    f.scales.shake = 0.0f;
    f.scales.lines = 0.5f;
    const auto r = f.hit("blast", 7.0f); // clamped to 1
    EXPECT_EQ(r.shake, 0.0f);
    EXPECT_NEAR(r.lines, 0.4f, 1e-5f);
    EXPECT_EQ(f.hit("blast", std::nanf("")).hitStop, 0.0f);
}

TEST(ImpactFeedback, UnknownKindIsBluntAndOwnKindsAreUsed) {
    khy::ImpactFeedback f;
    EXPECT_EQ(f.hit("nope", 1.0f).shake, f.hit("blunt", 1.0f).shake);
    khy::ImpactFeedback::Kind k;
    k.shake = 0.9f;
    k.hitStop = 0.0f;
    f.kinds["sledge"] = k;
    EXPECT_NEAR(f.hit("sledge", 1.0f).shake, 0.9f, 1e-5f);
    EXPECT_EQ(f.hit("sledge", 1.0f).hitStop, 0.0f);
}
