// The charged strike (khy/ChargedStrike.h): hold to charge, the wind-up grows with the charge, a release in the
// sweet spot gets the bonus, holding too long loses it, and the force and the break's size grow with the charge.
#include "khy/ChargedStrike.h"

#include <gtest/gtest.h>

namespace {

khy::ChargeState holdFor(khy::ChargedStrike& c, float seconds) {
    const float dt = 1.0f / 60.0f;
    for (int tStep = 0; float(tStep) * dt < seconds - 1e-4f; ++tStep) c.update(dt, true);
    c.update(dt, false);
    return c.state();
}

} // namespace

TEST(ChargedStrike, TheWindUpGrowsWhileHeldAndTheReleaseIsOneFrame) {
    khy::ChargeSettings s;
    s.maxS = 1.0f;
    s.windBack = 0.8f;
    khy::ChargedStrike c(s);
    float last = -1.0f;
    for (int i = 0; i < 60; ++i) {
        c.update(1.0f / 60.0f, true);
        EXPECT_GE(c.state().windBack, last) << "the arm only goes further back while held";
        last = c.state().windBack;
    }
    EXPECT_NEAR(c.state().charge, 1.0f, 0.02f);
    EXPECT_NEAR(c.state().windBack, 0.8f, 0.02f) << "a full charge reaches wind_back of the clip's wind-up";
    c.update(1.0f / 60.0f, false);
    EXPECT_TRUE(c.state().released);
    c.update(1.0f / 60.0f, false);
    EXPECT_FALSE(c.state().released) << "the release is reported for one frame only";
}

TEST(ChargedStrike, TheSweetSpotGivesTheBonusAndHoldingTooLongLosesIt) {
    khy::ChargeSettings s;
    s.maxS = 1.0f;
    s.sweetFrom = 0.8f;
    s.sweetOverS = 0.25f;
    s.sweetBonus = 2.0f;
    khy::ChargedStrike c(s);
    const khy::ChargeState early = holdFor(c, 0.5f);
    EXPECT_FALSE(early.sweet);
    EXPECT_NEAR(early.damage, early.force, 1e-5f);
    const khy::ChargeState sweet = holdFor(c, 0.9f);
    EXPECT_TRUE(sweet.sweet);
    EXPECT_NEAR(sweet.damage, sweet.force * 2.0f, 1e-5f);
    const khy::ChargeState late = holdFor(c, 1.5f);
    EXPECT_FALSE(late.sweet) << "held past full for longer than sweet_over_s";
    EXPECT_NEAR(late.charge, 1.0f, 1e-5f) << "still a full-force release";
}

TEST(ChargedStrike, ForceAndBreakSizeGrowWithTheChargeAndATapShowsNoWindUp) {
    khy::ChargeSettings s;
    s.maxS = 1.0f;
    khy::ChargedStrike c(s);
    const khy::ChargeState tap = holdFor(c, 0.05f);
    EXPECT_TRUE(tap.tap);
    const khy::ChargeState half = holdFor(c, 0.5f);
    const khy::ChargeState full = holdFor(c, 1.0f);
    EXPECT_LT(tap.force, half.force);
    EXPECT_LT(half.force, full.force);
    EXPECT_LT(half.radius, full.radius) << "a harder hit breaks a bigger area";
    EXPECT_NEAR(full.force, s.forceMax, 0.02f);
    c.update(0.05f, true);
    EXPECT_EQ(c.state().windBack, 0.0f) << "under tap_s the arm doesn't wind back (a quick shove)";
    c.cancel();
    c.update(0.05f, false);
    EXPECT_FALSE(c.state().released) << "a cancelled charge never strikes";
}
