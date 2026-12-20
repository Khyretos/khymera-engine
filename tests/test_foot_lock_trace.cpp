// G731: the foot lock trace (khy/FootLockTrace.h) adds a planted foot's slide to the part of the lock it happened in and
// keeps the plants that slid furthest, with when they began and their biggest one-frame jump.
#include "khy/FootLockTrace.h"

#include <gtest/gtest.h>

#include <string>
#include <utility>
#include <vector>

using khy::FootLockTrace;

namespace {
// One plant of `foot`: down at `start` s, then each move (metres along x) in its phase, one frame each (1/60 s); then up.
void plant(FootLockTrace& t, int foot, double start, const std::vector<std::pair<float, FootLockTrace::Phase>>& moves) {
    double now = start;
    float x = 0.0f;
    t.step(foot, true, glm::vec2(x, 0.0f), FootLockTrace::TakingHold, now);
    for (const auto& [move, phase] : moves) {
        now += 1.0 / 60.0;
        x += move;
        t.step(foot, true, glm::vec2(x, 0.0f), phase, now);
    }
    t.step(foot, false, glm::vec2(x, 0.0f), FootLockTrace::NoHold, now + 1.0 / 60.0);
}
} // namespace

TEST(FootLockTrace, ASlideCountsInThePartOfTheLockItHappenedIn) {
    FootLockTrace t;
    // 1 cm taking hold, then 4 cm while held (one 3 cm jump), then 2 cm letting go.
    plant(t, 0, 1.0, { { 0.01f, FootLockTrace::TakingHold }, { 0.01f, FootLockTrace::Held }, { 0.03f, FootLockTrace::Held },
                       { 0.02f, FootLockTrace::LettingGo } });
    ASSERT_EQ(t.plants(), 1);
    EXPECT_NEAR(t.phaseCm(FootLockTrace::TakingHold), 1.0, 1e-3);
    EXPECT_NEAR(t.phaseCm(FootLockTrace::Held), 4.0, 1e-3);
    EXPECT_NEAR(t.phaseCm(FootLockTrace::LettingGo), 2.0, 1e-3);
    EXPECT_NEAR(t.phaseCm(FootLockTrace::NoHold), 0.0, 1e-9);
    EXPECT_EQ(t.worstPhase(), FootLockTrace::Held);
    EXPECT_NEAR(t.jumpWorstCm(), 3.0, 1e-3);
    ASSERT_EQ(t.worst().size(), 1u);
    const FootLockTrace::Plant& p = t.worst().front();
    EXPECT_EQ(p.foot, 0);
    EXPECT_DOUBLE_EQ(p.startSeconds, 1.0);
    EXPECT_EQ(p.frames, 5);
    EXPECT_NEAR(p.cm, 7.0, 1e-3);
    EXPECT_NEAR(p.jumpCm, 3.0, 1e-3);
    EXPECT_EQ(p.jumpPhase, FootLockTrace::Held);
    EXPECT_NEAR(p.jumpSeconds, 1.0 + 3.0 / 60.0, 1e-9);
}

TEST(FootLockTrace, ItKeepsTheFurthestPlantsFurthestFirst) {
    FootLockTrace t(2);
    plant(t, 0, 0.0, { { 0.02f, FootLockTrace::Held } });
    plant(t, 1, 1.0, { { 0.09f, FootLockTrace::Held } });
    plant(t, 0, 2.0, { { 0.01f, FootLockTrace::Held } });
    plant(t, 1, 3.0, { { 0.05f, FootLockTrace::LettingGo } });
    EXPECT_EQ(t.plants(), 4);
    ASSERT_EQ(t.worst().size(), 2u);
    EXPECT_NEAR(t.worst()[0].cm, 9.0, 1e-3);
    EXPECT_DOUBLE_EQ(t.worst()[0].startSeconds, 1.0);
    EXPECT_NEAR(t.worst()[1].cm, 5.0, 1e-3);
    EXPECT_EQ(t.worst()[1].foot, 1);
    EXPECT_NEAR(t.phaseCmPerPlant(FootLockTrace::Held), 12.0 / 4.0, 1e-3);
}

TEST(FootLockTrace, BothFeetArePlantsOfTheirOwnAndAPlantStillDownIsNotCounted) {
    FootLockTrace t;
    t.step(0, true, glm::vec2(0.0f), FootLockTrace::Held, 0.0);
    t.step(1, true, glm::vec2(5.0f, 0.0f), FootLockTrace::Held, 0.0);
    t.step(0, true, glm::vec2(0.01f, 0.0f), FootLockTrace::Held, 0.1); // the left foot: 1 cm
    t.step(1, true, glm::vec2(5.0f, 0.0f), FootLockTrace::Held, 0.1);  // the right foot: still
    t.step(0, false, glm::vec2(0.01f, 0.0f), FootLockTrace::NoHold, 0.2);
    EXPECT_EQ(t.plants(), 1); // the right foot is still down
    EXPECT_NEAR(t.phaseCm(FootLockTrace::Held), 1.0, 1e-3);
    // A foot lifting without a plant under way counts nothing.
    t.step(0, false, glm::vec2(0.0f), FootLockTrace::NoHold, 0.3);
    EXPECT_EQ(t.plants(), 1);
}

TEST(FootLockTrace, TheReportNamesEachPartAndTheWorstPlants) {
    FootLockTrace t;
    EXPECT_NE(t.report().find("0 plants"), std::string::npos);
    EXPECT_NE(t.report().find("worst plants: -"), std::string::npos);
    plant(t, 1, 2.5, { { 0.04f, FootLockTrace::Held } });
    const std::string r = t.report();
    EXPECT_NE(r.find("1 plants; cm a plant: taking hold 0.00, held 4.00, letting go 0.00, no hold 0.00 (most: held)"), std::string::npos) << r;
    EXPECT_NE(r.find("worst plants: right at 2.50 s"), std::string::npos) << r;
    EXPECT_NE(r.find("jump 4.0 cm"), std::string::npos) << r;
    t.clear();
    EXPECT_EQ(t.plants(), 0);
    EXPECT_TRUE(t.worst().empty());
}

// Close-out (85% rule): the edges. A foot number that is not 0 or 1 is ignored, a phase past the last counts as no hold,
// keep 0 keeps no plants but still counts them, every part has its log name, and clear() forgets a plant still under
// way and the biggest jump too.
TEST(FootLockTrace, TheEdgesAreSafe) {
    FootLockTrace t(0);
    t.step(-1, true, glm::vec2(0.0f), FootLockTrace::Held, 0.0);
    t.step(2, true, glm::vec2(0.0f), FootLockTrace::Held, 0.0);
    t.step(2, false, glm::vec2(1.0f, 0.0f), FootLockTrace::NoHold, 0.1);
    EXPECT_EQ(t.plants(), 0) << "no foot but 0 and 1";
    EXPECT_EQ(t.worstPhase(), FootLockTrace::NoHold) << "nothing slid yet";
    EXPECT_DOUBLE_EQ(t.phaseCmPerPlant(FootLockTrace::Held), 0.0) << "no plants: no division by zero";

    plant(t, 0, 0.0, { { 0.03f, FootLockTrace::kPhases } });
    EXPECT_EQ(t.plants(), 1);
    EXPECT_TRUE(t.worst().empty()) << "keep 0: none kept";
    EXPECT_NEAR(t.phaseCm(FootLockTrace::NoHold), 3.0, 1e-3) << "a phase past the last counts as no hold";
    EXPECT_EQ(t.worstPhase(), FootLockTrace::NoHold);
    EXPECT_NEAR(t.jumpWorstCm(), 3.0, 1e-3);
    EXPECT_NE(t.report().find("(most: no hold)"), std::string::npos) << t.report();
    EXPECT_NE(t.report().find("worst plants: -"), std::string::npos) << t.report();

    EXPECT_STREQ(FootLockTrace::phaseName(FootLockTrace::TakingHold), "taking hold");
    EXPECT_STREQ(FootLockTrace::phaseName(FootLockTrace::Held), "held");
    EXPECT_STREQ(FootLockTrace::phaseName(FootLockTrace::LettingGo), "letting go");
    EXPECT_STREQ(FootLockTrace::phaseName(FootLockTrace::NoHold), "no hold");
    EXPECT_STREQ(FootLockTrace::phaseName(FootLockTrace::kPhases), "no hold");

    // A foot down when clear() comes: lifting it afterwards counts nothing.
    t.step(1, true, glm::vec2(0.0f), FootLockTrace::Held, 1.0);
    t.step(1, true, glm::vec2(0.05f, 0.0f), FootLockTrace::Held, 1.1);
    t.clear();
    t.step(1, false, glm::vec2(0.05f, 0.0f), FootLockTrace::NoHold, 1.2);
    EXPECT_EQ(t.plants(), 0);
    EXPECT_DOUBLE_EQ(t.jumpWorstCm(), 0.0);
    EXPECT_DOUBLE_EQ(t.phaseCm(FootLockTrace::NoHold), 0.0);
}
