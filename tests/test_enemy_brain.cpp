#include "khy/EnemyBrain.h"

#include <gtest/gtest.h>

using namespace khy;
using namespace khy::enemy;

namespace {

Senses seen(float dist) {
    Senses s;
    s.feet = glm::vec3(0.0f);
    s.facing = glm::vec3(0.0f, 0.0f, 1.0f);
    s.hasTarget = true;
    s.targetFeet = glm::vec3(0.0f, 0.0f, dist);
    s.targetFacing = glm::vec3(0.0f, 0.0f, -1.0f);
    return s;
}

// Runs the brain for `seconds` with the same senses.
Decision run(Brain& b, const Senses& s, float seconds, AttackTokens* t = nullptr, CombatantId id = 1) {
    Decision d;
    for (int xStep = 0; float(xStep) * 0.05f < seconds; ++xStep) d = b.think(s, 0.05f, t, id);
    return d;
}

} // namespace

TEST(EnemyBrain, PatrolsUntilItSeesTheTarget) {
    Brain b;
    b.setPatrol({ glm::vec3(5, 0, 0), glm::vec3(-5, 0, 0) });
    Senses s;
    Decision d = b.think(s, 0.05f);
    EXPECT_EQ(d.mode, Mode::Patrol);
    EXPECT_GT(glm::length(d.velocity), 0.5f);
    d = run(b, seen(8.0f), 0.1f);
    EXPECT_EQ(d.mode, Mode::Alert);
}

TEST(EnemyBrain, BehindItOnlyHearsClose) {
    Brain b;
    Senses s = seen(-8.0f); // behind it
    EXPECT_EQ(run(b, s, 0.2f).mode, Mode::Patrol);
    Brain c;
    EXPECT_EQ(run(c, seen(-3.0f), 0.2f).mode, Mode::Alert);
}

TEST(EnemyBrain, ApproachesThenCirclesAndStrikesWithAToken) {
    Personality p;
    p.aggression = 1.0f;
    Brain b(p);
    AttackTokens t(1);
    Senses s = seen(8.0f);
    run(b, s, 1.0f, &t);
    EXPECT_EQ(b.mode(), Mode::Approach);
    s = seen(2.9f);
    run(b, s, 0.1f, &t);
    EXPECT_EQ(b.mode(), Mode::Circle);
    bool swung = false;
    for (int i = 0; i < 200 && !swung; ++i) {
        s = seen(b.mode() == Mode::Attack ? 1.5f : 2.9f);
        const Decision d = b.think(s, 0.05f, &t, 1);
        swung = d.action == Decision::Action::Light || d.action == Decision::Action::Heavy;
    }
    EXPECT_TRUE(swung);
    EXPECT_TRUE(t.holds(1));
}

TEST(EnemyBrain, OnlyTokenHoldersStrike) {
    Personality p;
    p.aggression = 1.0f;
    AttackTokens t(1);
    ASSERT_TRUE(t.request(99)); // somebody else holds the only token
    Brain b(p);
    run(b, seen(2.9f), 0.6f, &t); // noticing it, circling
    for (int i = 0; i < 200; ++i) {
        const Decision d = b.think(seen(2.9f), 0.05f, &t, 1);
        EXPECT_NE(d.action, Decision::Action::Light);
        EXPECT_NE(d.action, Decision::Action::Heavy);
    }
    EXPECT_EQ(b.mode(), Mode::Circle);
    t.release(99);
    bool swung = false;
    for (int i = 0; i < 100 && !swung; ++i) {
        const Decision d = b.think(seen(b.mode() == Mode::Attack ? 1.5f : 2.9f), 0.05f, &t, 1);
        swung = d.action == Decision::Action::Light || d.action == Decision::Action::Heavy;
    }
    EXPECT_TRUE(swung);
}

TEST(EnemyBrain, TokensAreLimited) {
    AttackTokens t(2);
    EXPECT_TRUE(t.request(1));
    EXPECT_TRUE(t.request(2));
    EXPECT_FALSE(t.request(3));
    EXPECT_TRUE(t.request(1)); // already holds
    t.release(1);
    EXPECT_TRUE(t.request(3));
    EXPECT_EQ(t.out(), 2);
    t.setMax(0);
    EXPECT_EQ(t.max(), 1);
}

TEST(EnemyBrain, ReadsASwingAndGuardsOrDodges) {
    Personality p;
    p.reaction = 0.1f;
    p.accuracy = 1.0f;
    p.dodgeChance = 0.0f;
    p.parryChance = 0.0f;
    Brain b(p);
    run(b, seen(2.9f), 1.0f); // up to circling
    Senses s = seen(2.0f);
    s.targetState = Combatant::State::Windup;
    s.targetWindupLeft = 0.5f;
    s.targetSwingFrom = SwingFrom::Left;
    bool up = false;
    SwingFrom side = SwingFrom::Any;
    for (int i = 0; i < 10; ++i) {
        const Decision d = b.think(s, 0.05f);
        if (d.action == Decision::Action::GuardUp) {
            up = true;
            side = d.side;
        }
    }
    EXPECT_TRUE(up);
    EXPECT_EQ(side, SwingFrom::Left);
}

TEST(EnemyBrain, TooSlowAMindIsNotReady) {
    Personality p;
    p.reaction = 5.0f;
    Brain b(p);
    run(b, seen(2.9f), 1.0f);
    Senses s = seen(2.0f);
    s.targetState = Combatant::State::Windup;
    for (int i = 0; i < 20; ++i) EXPECT_NE(b.think(s, 0.05f).action, Decision::Action::GuardUp);
}

TEST(EnemyBrain, DodgesWhenItAlwaysDodges) {
    Personality p;
    p.reaction = 0.05f;
    p.dodgeChance = 1.0f;
    Brain b(p);
    run(b, seen(2.9f), 1.0f);
    Senses s = seen(2.0f);
    s.targetState = Combatant::State::Windup;
    bool dodged = false;
    for (int i = 0; i < 10; ++i) dodged |= b.think(s, 0.05f).action == Decision::Action::Dodge;
    EXPECT_TRUE(dodged);
}

TEST(EnemyBrain, HoldsItsWoundThenFleesWhenItsHeartIsGone) {
    Personality p;
    p.woundedHealth = 0.5f;
    p.woundedTime = 0.5f;
    Brain b(p);
    run(b, seen(2.9f), 1.0f);
    Senses s = seen(2.9f);
    s.healthFraction = 0.4f;
    bool wounded = false;
    for (int i = 0; i < 3; ++i) wounded |= b.think(s, 0.05f).wounded;
    // Morale 0.7 - 0.6 * 1.4 < 0: it flees at once (flee wins over holding the wound).
    EXPECT_EQ(b.mode(), Mode::Flee);
    EXPECT_FALSE(wounded);
    const Decision d = b.think(s, 0.05f);
    EXPECT_GT(glm::dot(d.velocity, glm::vec3(0, 0, -1)), 1.0f); // away from the target
}

TEST(EnemyBrain, HoldsItsWoundWhenItsHeartHolds) {
    Personality p;
    p.woundedHealth = 0.6f;
    p.woundMorale = 0.1f;
    Brain b(p);
    run(b, seen(2.9f), 1.0f);
    Senses s = seen(2.9f);
    s.healthFraction = 0.55f;
    bool wounded = false;
    for (int i = 0; i < 3; ++i) wounded |= b.think(s, 0.05f).wounded;
    EXPECT_TRUE(wounded);
    EXPECT_EQ(b.mode(), Mode::Wounded);
}

TEST(EnemyBrain, AFallenAllyTakesHeart) {
    Brain b;
    const float before = b.morale();
    Senses s = seen(2.9f);
    s.alliesDeadNearby = 1;
    b.think(s, 0.05f);
    EXPECT_LT(b.morale(), before);
}

TEST(EnemyBrain, CowersThenReturns) {
    Personality p;
    p.cowerTime = 0.5f;
    p.moraleRecovery = 1.0f;
    Brain b(p);
    b.frighten(0.6f); // morale 0.1: below fleeMorale
    run(b, seen(3.0f), 0.1f);
    EXPECT_EQ(b.mode(), Mode::Flee);
    Senses gone; // it got away
    run(b, gone, 0.1f);
    EXPECT_EQ(b.mode(), Mode::Cower);
    run(b, gone, 1.5f);
    EXPECT_EQ(b.mode(), Mode::Patrol);
}

TEST(EnemyBrain, DeadStaysDeadAndReleasesItsToken) {
    AttackTokens t(1);
    ASSERT_TRUE(t.request(1));
    Brain b;
    Senses s = seen(2.0f);
    s.alive = false;
    EXPECT_EQ(b.think(s, 0.05f, &t, 1).mode, Mode::Dead);
    EXPECT_EQ(t.out(), 0);
}

TEST(EnemyBrain, SameSeedSameChoices) {
    Personality p;
    p.aggression = 0.8f;
    auto trace = [&](uint32_t seed) {
        Brain b(p, seed);
        std::vector<int> out;
        for (int i = 0; i < 400; ++i) {
            const Decision d = b.think(seen(i % 80 < 40 ? 2.9f : 1.5f), 0.05f);
            out.push_back(static_cast<int>(d.mode) * 10 + static_cast<int>(d.action));
        }
        return out;
    };
    EXPECT_EQ(trace(7), trace(7));
}
