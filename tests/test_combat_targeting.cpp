// Free-flow targeting (task 184, khy/CombatTargeting.h): the soft lock by stick direction, the hard lock, the step to the enemy within the body's
// limits, and the dodge-cancel that goes with it (khy/Combat.h).
#include "khy/Combat.h"
#include "khy/CombatTargeting.h"

#include <gtest/gtest.h>

#include <cmath>

namespace {

using namespace khy;
using namespace khy::targeting;

constexpr float kDt = 1.0f / 60.0f;

Candidate enemy(CombatantId id, float x, float z, float threat = 0.0f) { return Candidate{ id, glm::vec3(x, 0.0f, z), threat }; }

TEST(Targeting, TheStickPicksTheEnemyInItsDirection) {
    const std::vector<Candidate> es = { enemy(1, -4.0f, 0.0f), enemy(2, 4.0f, 0.0f), enemy(3, 0.0f, 3.0f) };
    const glm::vec3 me(0.0f), facing(0.0f, 0.0f, 1.0f);
    EXPECT_EQ(pick(me, facing, glm::vec3(1.0f, 0.0f, 0.0f), es, 0), 2u) << "stick right: the one on the right";
    EXPECT_EQ(pick(me, facing, glm::vec3(-1.0f, 0.0f, 0.0f), es, 0), 1u);
    EXPECT_EQ(pick(me, facing, glm::vec3(0.0f, 0.0f, -1.0f), es, 0), 0u) << "nobody behind: none chosen, it does not turn the fighter round";
    EXPECT_EQ(pick(me, facing, glm::vec3(0.0f), es, 0), 3u) << "no stick: the one in front";
}

TEST(Targeting, NearAndDangerousCountAndTheChosenOneIsStickyButNotForever) {
    const glm::vec3 me(0.0f), facing(0.0f, 0.0f, 1.0f), aim(0.0f, 0.0f, 1.0f);
    std::vector<Candidate> es = { enemy(1, 0.5f, 6.0f), enemy(2, -0.5f, 6.0f) };
    EXPECT_EQ(pick(me, facing, aim, es, 0), 1u) << "a tie goes to the lower id";
    EXPECT_EQ(pick(me, facing, aim, es, 2), 2u) << "the chosen one stays";
    es[0].threat = 1.0f; // it winds up a blow
    EXPECT_EQ(pick(me, facing, aim, es, 2), 1u) << "an enemy about to strike beats the stickiness";
    es = { enemy(1, 0.0f, 9.0f), enemy(2, 0.0f, 2.0f) };
    EXPECT_EQ(pick(me, facing, aim, es, 0), 2u) << "nearer wins on equal footing";
}

TEST(Targeting, TheConeKeepsFarOffEnemiesOut) {
    const std::vector<Candidate> es = { enemy(1, 4.0f, 0.1f) }; // almost 90 degrees to the right
    Config c;
    c.coneDegrees = 45.0f;
    EXPECT_EQ(pick(glm::vec3(0.0f), glm::vec3(0, 0, 1), glm::vec3(0.0f, 0.0f, 1.0f), es, 0, c), 0u);
    c.coneDegrees = 100.0f;
    EXPECT_EQ(pick(glm::vec3(0.0f), glm::vec3(0, 0, 1), glm::vec3(0.0f, 0.0f, 1.0f), es, 0, c), 1u);
}

TEST(Targeting, AHardLockStaysUntilItsEnemyIsGoneOrFarAndAFlickWalksAlongTheLine) {
    const glm::vec3 me(0.0f), facing(0.0f, 0.0f, 1.0f);
    std::vector<Candidate> es = { enemy(1, 0.0f, 3.0f), enemy(2, 3.0f, 3.0f), enemy(3, 6.0f, 3.0f) };
    Lock lock;
    EXPECT_TRUE(lock.toggle(me, facing, es));
    EXPECT_EQ(lock.target, 1u) << "locks the one in front";
    EXPECT_EQ(lock.flick(glm::vec3(1.0f, 0.0f, 0.0f), es), 2u) << "right of 1 is 2";
    EXPECT_EQ(lock.flick(glm::vec3(1.0f, 0.0f, 0.0f), es), 3u) << "and right of 2 is 3";
    EXPECT_EQ(lock.flick(glm::vec3(1.0f, 0.0f, 0.0f), es), 3u) << "nobody further: it stays";
    EXPECT_EQ(lock.flick(glm::vec3(-1.0f, 0.0f, 0.0f), es), 2u);
    es.erase(es.begin() + 1); // enemy 2 dies
    EXPECT_FALSE(lock.update(me, es)) << "its enemy is gone: it lets go";
    EXPECT_EQ(lock.target, 0u);
    EXPECT_TRUE(lock.toggle(me, facing, es));
    es = { enemy(1, 0.0f, 30.0f) };
    EXPECT_FALSE(lock.update(me, es)) << "too far";
    EXPECT_TRUE(lock.toggle(me, facing, { enemy(1, 0.0f, 3.0f) }));
    EXPECT_FALSE(lock.toggle(me, facing, es)) << "a second press lets go";
    Lock none;
    EXPECT_FALSE(none.toggle(me, facing, {})) << "nothing to lock";
}

TEST(Targeting, ItTurnsAndStepsWithinTheBodyAndNeverReachesFar) {
    Config c;
    // An enemy 3 m to the right while facing +z: it turns 720 deg/s * dt, and steps at most stepSpeed.
    Approach a = approach(glm::vec3(0.0f), glm::vec3(0, 0, 1), glm::vec3(3.0f, 0.0f, 0.0f), kDt, c);
    EXPECT_TRUE(a.reaches);
    EXPECT_FALSE(a.arrived);
    EXPECT_NEAR(a.yawDegrees, 12.0f, 0.01f) << "720 degrees a second for one frame";
    EXPECT_NEAR(glm::length(a.velocity), 7.0f, 0.01f) << "a sprint, not a jump: 3 m would be 180 m/s in one frame";
    EXPECT_GT(a.velocity.x, 6.9f);
    // Out of reach: faces, does not step.
    a = approach(glm::vec3(0.0f), glm::vec3(0, 0, 1), glm::vec3(9.0f, 0.0f, 0.0f), kDt, c);
    EXPECT_FALSE(a.reaches);
    EXPECT_EQ(a.velocity, glm::vec3(0.0f));
    EXPECT_GT(a.yawDegrees, 0.0f);
    // Close: it takes only the gap, so it does not overshoot the stopping distance.
    a = approach(glm::vec3(0.0f), glm::vec3(1, 0, 0), glm::vec3(1.3f, 0.0f, 0.0f), kDt, c);
    EXPECT_FALSE(a.arrived);
    EXPECT_NEAR(glm::length(a.velocity) * kDt, 0.1f, 1e-3f);
    a = approach(glm::vec3(0.0f), glm::vec3(1, 0, 0), glm::vec3(1.0f, 0.0f, 0.0f), kDt, c);
    EXPECT_TRUE(a.arrived);
    EXPECT_EQ(a.velocity, glm::vec3(0.0f));
    // The turn goes the short way round: facing -x almost (just past +z), the enemy at +x - 10 degrees: left past 180 would be long.
    a = approach(glm::vec3(0.0f), glm::vec3(-0.1f, 0.0f, -1.0f), glm::vec3(-1.0f, 0.0f, 0.0f), kDt, c);
    EXPECT_NEAR(std::abs(std::remainder(a.yawDegrees - glm::degrees(std::atan2(-0.1f, -1.0f)), 360.0f)), 12.0f, 0.1f);
}

TEST(Targeting, TheStepAddsUpToTheGapInSomeFramesWithoutOvershooting) {
    Config c;
    glm::vec3 me(0.0f);
    const glm::vec3 foe(3.5f, 0.0f, 0.0f);
    int frames = 0;
    for (; frames < 200; ++frames) {
        const Approach a = approach(me, glm::vec3(1, 0, 0), foe, kDt, c);
        if (a.arrived) break;
        me += a.velocity * kDt;
    }
    EXPECT_LT(frames, 60);
    EXPECT_NEAR(glm::length(foe - me), c.stopDistance, 0.02f);
    EXPECT_GT(frames, 15) << "2.3 m at 7 m/s takes at least 0.3 s: it is not a teleport";
}

TEST(Combat, ADodgeCancelsTheRecoveryOfASwingAndAMostlyDoneDodgeCanSwing) {
    CombatStats s = CombatStats::fighter();
    Combatant a(1, 0, s);
    a.place({ 0, 0, 0 }, { 0, 0, 1 });
    AttackDesc swing = AttackDesc::light();
    ASSERT_TRUE(a.attack(swing));
    // Through the windup and the active part, into recovery.
    while (a.state() != Combatant::State::Recovery) a.update(kDt);
    EXPECT_TRUE(a.dodge()) << "the recovery is over for a dodge";
    EXPECT_EQ(a.state(), Combatant::State::Dodging);
    EXPECT_FALSE(a.canAttack()) << "just started";
    EXPECT_FALSE(a.attack(swing));
    for (int i = 0; i < 12; ++i) a.update(kDt); // 0.2 s of 0.3
    EXPECT_TRUE(a.dodgeChains());
    EXPECT_TRUE(a.canAttack());
    EXPECT_TRUE(a.attack(swing)) << "dodge-cancel into a swing";
    EXPECT_EQ(a.state(), Combatant::State::Windup);
    // A windup cannot be dodged out of (it is committed).
    EXPECT_FALSE(a.dodge());
    // Off: back to the old rule.
    CombatStats strict = CombatStats::fighter();
    strict.dodgeCancel = false;
    Combatant b(2, 0, strict);
    ASSERT_TRUE(b.attack(swing));
    while (b.state() != Combatant::State::Recovery) b.update(kDt);
    EXPECT_FALSE(b.dodge());
}

} // namespace
