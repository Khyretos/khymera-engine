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

// Split screen: a hit reaches only the views of the players it names; the others neither stop nor show lines.
TEST(ImpactViews, OnlyTheNamedPlayersStop) {
    khy::ImpactViews v;
    const int players[] = { 1, 3 };
    const unsigned reach = khy::ImpactViews::mask(players, 2);
    EXPECT_EQ(reach, 0b0101u);
    for (int i = 0; i < khy::ImpactViews::kMax; ++i)
        if (reach & (1u << i)) { v.stop(i, 0.1f, 0.05f); v.lines(i, 0.6f, 0.2f); }
    EXPECT_FLOAT_EQ(v.speed(0), 0.05f);
    EXPECT_FLOAT_EQ(v.speed(1), 1.0f);
    EXPECT_FLOAT_EQ(v.speed(2), 0.05f);
    EXPECT_GT(v.linesAlpha(0), 0.5f);
    EXPECT_EQ(v.linesAlpha(1), 0.0f);
    v.tick(0.21f); // real time: the stop is over, the lines too
    EXPECT_FLOAT_EQ(v.speed(0), 1.0f);
    EXPECT_EQ(v.linesAlpha(0), 0.0f);
    EXPECT_EQ(khy::ImpactViews::mask(nullptr, 0), 0b1111u); // nobody named: every view
    EXPECT_FLOAT_EQ(v.speed(7), 1.0f);                      // out of range: plays on
}

// A second, lighter hit during a stop keeps the longer stop and the slower speed; weak lines don't cut strong ones short.
TEST(ImpactViews, StrongerWins) {
    khy::ImpactViews v;
    v.stop(1, 0.1f, 0.05f);
    v.stop(1, 0.03f, 0.3f);
    EXPECT_FLOAT_EQ(v.views[1].stopLeft, 0.1f);
    EXPECT_FLOAT_EQ(v.speed(1), 0.05f);
    v.lines(1, 0.8f, 0.3f);
    v.lines(1, 0.2f, 0.1f);
    EXPECT_FLOAT_EQ(v.views[1].linesStrength, 0.8f);
}

// The kick grows with the force and the shake's scale turns it down too (camera motion, as the shake).
TEST(ImpactFeedback, TheKickGrowsWithForceAndFollowsTheShakeScale) {
    khy::ImpactFeedback f;
    f.kinds["sledge"].kick = 2.0f;
    f.kinds["sledge"].fovPunch = 3.0f;
    EXPECT_NEAR(f.hit("sledge", 1.0f).kick, 2.0f, 1e-5f);
    EXPECT_NEAR(f.hit("sledge", 0.5f).kick, 1.0f, 1e-5f);
    EXPECT_NEAR(f.hit("sledge", 0.5f).fovPunch, 1.5f, 1e-5f);
    EXPECT_EQ(f.hit("blunt", 1.0f).kick, 0.0f) << "built-in kinds have no kick unless a game gives one";
    f.scales.shake = 0.0f;
    EXPECT_EQ(f.hit("sledge", 1.0f).kick, 0.0f);
}
