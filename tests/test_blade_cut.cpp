// Task 177: blade resistance (a blade cuts through or stops in a body by its energy), the force back on the attacker's
// arm, bleeding, and a cut limb drawn (khy/BoneCut.h: the branch shrunk to its joint).
#include "khy/BoneCut.h"
#include "khy/Combat.h"
#include "khy/Wounds.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <cmath>
#include <vector>

namespace {

using khy::AttackDesc;
using khy::Combatant;
using khy::CombatStats;
using khy::HitOutcome;
using khy::StrikeCut;

// A chain 0 - 1 - 2 - 3 with a second child 4 under 1 (an arm: shoulder, upper arm, forearm, hand; 4 a strap).
const std::vector<int> kParents = { -1, 0, 1, 2, 1 };

// Bone i at (i, 0, 0), not turned.
std::vector<glm::mat4> line() {
    std::vector<glm::mat4> w;
    w.reserve(5);
    for (int i = 0; i < 5; ++i) w.push_back(glm::translate(glm::mat4(1.0f), glm::vec3(static_cast<float>(i), 0.0f, 0.0f)));
    return w;
}

// Where bone `b` puts a point half a metre out along its own x (a skin vertex on it).
glm::vec3 skinPoint(const std::vector<glm::mat4>& w, int b) { return glm::vec3(w[static_cast<size_t>(b)] * glm::vec4(0.5f, 0.2f, 0.0f, 1.0f)); }

khy::HitboxSet person() {
    khy::HitboxSet set;
    for (const char* name : { "chest", "neck", "head", "right upper arm", "right forearm", "right hand", "left thigh" }) {
        khy::BoneCapsule c;
        c.name = name;
        set.capsules.push_back(c);
    }
    khy::applyWoundDefaults(set);
    return set;
}

// A sword's clean cut: 1.4 kg, 26 kg m/s (about 241 J).
AttackDesc swordCut(float momentum = 26.0f) {
    AttackDesc a = AttackDesc::light();
    a.cut = StrikeCut::Edge;
    a.bladeMass = 1.4f;
    a.momentum = momentum;
    a.poiseDamage = 0.0f;
    return a;
}

khy::HurtBox boxOf(const khy::HitboxSet& set, const char* name, glm::vec3 a, glm::vec3 b, float r) {
    khy::HurtBox h;
    h.part = set.find(name);
    h.shape = khy::Capsule{ a, b, r };
    return h;
}

} // namespace

TEST(BoneCut, ABranchIsTheBoneAndEverythingUnderIt) {
    const std::vector<bool> arm = khy::boneBranch(kParents, 1);
    EXPECT_EQ(arm, (std::vector<bool>{ false, true, true, true, true }));
    const std::vector<bool> hand = khy::boneBranch(kParents, 3);
    EXPECT_EQ(hand, (std::vector<bool>{ false, false, false, true, false }));
    const std::vector<bool> none = khy::boneBranch(kParents, 9);
    EXPECT_EQ(none, (std::vector<bool>(5, false)));
}

TEST(BoneCut, ACutBranchShrinksToItsJointAndTheRestStays) {
    std::vector<glm::mat4> w = line();
    const std::vector<glm::mat4> before = w;
    khy::cutBoneWorld(kParents, w, { 2 });
    // The forearm and the hand: their skin meets at the elbow (bone 2's joint, x = 2).
    for (int b : { 2, 3 }) EXPECT_LT(glm::length(skinPoint(w, b) - glm::vec3(2, 0, 0)), 0.01f) << b;
    // The shoulder, the upper arm and the strap are drawn as before.
    for (int b : { 0, 1, 4 }) EXPECT_LT(glm::length(skinPoint(w, b) - skinPoint(before, b)), 1e-5f) << b;
}

TEST(BoneCut, TheLoosePieceKeepsOnlyItsBranch) {
    std::vector<glm::mat4> w = line();
    const std::vector<glm::mat4> before = w;
    khy::cutBoneWorld(kParents, w, {}, 2);
    for (int b : { 2, 3 }) EXPECT_LT(glm::length(skinPoint(w, b) - skinPoint(before, b)), 1e-5f) << b;
    for (int b : { 0, 1, 4 }) EXPECT_LT(glm::length(skinPoint(w, b) - glm::vec3(2, 0, 0)), 0.01f) << b;
    // Bones out of range change nothing.
    std::vector<glm::mat4> same = line();
    khy::cutBoneWorld(kParents, same, { -1, 7 }, 12);
    for (int b = 0; b < 5; ++b) EXPECT_EQ(same[static_cast<size_t>(b)], before[static_cast<size_t>(b)]);
}

TEST(BladeResistance, AStrongCutGoesThroughAForearmInOneBlow) {
    const khy::HitboxSet set = person();
    Combatant attacker(1, 0, CombatStats::fighter()), target(2, 1, CombatStats::fighter());
    attacker.place({ 0, 0, 0 }, { 0, 0, -1 });
    target.place({ 0, 0, -1 }, { 0, 0, 1 });
    target.setParts(set);
    const AttackDesc a = swordCut();
    const float energy = 26.0f * 26.0f / (2.0f * 1.4f);
    const khy::HurtBox fore = boxOf(set, "right forearm", { 0.3f, 1.1f, -1 }, { 0.3f, 1.3f, -1 }, 0.05f);
    // The attacker's strike cut comes from the attack (no setStrikeCut): ask through a started swing.
    ASSERT_TRUE(attacker.attack(a));
    const khy::HitEvent e = target.receive(attacker, a, { 0.3f, 1.2f, -1 }, &fore);
    EXPECT_NEAR(e.energy, energy, 0.5f);
    EXPECT_TRUE(e.cutThrough);
    EXPECT_FALSE(e.stuck);
    EXPECT_NEAR(e.absorbed, 200.0f, 1e-3f); // the forearm's default resistance
    EXPECT_TRUE(e.severed);                  // at once, though its sever health (30) had 20 left after the 10 damage
    EXPECT_TRUE(target.wounds().off(set.find("right hand")));
    // The momentum it lost goes back toward the attacker (+z), as the square root of the energy kept.
    const float kept = std::sqrt((energy - 200.0f) / energy);
    EXPECT_NEAR(e.bladeBack.z, 26.0f * (1.0f - kept), 0.05f);
    EXPECT_NEAR(e.bladeBack.x, 0.0f, 1e-4f);
}

TEST(BladeResistance, AWeakCutStopsInTheBodyAndHoldsTheAttacker) {
    khy::CombatWorld world;
    const khy::CombatantId a = world.add(0, CombatStats::fighter()), b = world.add(1, CombatStats::fighter());
    world.get(a).place({ 0, 0, 0 }, { 0, 0, -1 });
    world.get(b).place({ 0, 0, -1 }, { 0, 0, 1 });
    const khy::HitboxSet set = person();
    world.get(b).setParts(set);
    world.get(b).setHurtBoxes({ boxOf(set, "chest", { 0, 1.0f, -1 }, { 0, 1.4f, -1 }, 0.15f) });
    AttackDesc cut = swordCut(10.0f); // about 36 J: far under the body's 700
    cut.sweep = true;                 // a sweep too ends in the body it stops in
    ASSERT_TRUE(world.get(a).attack(cut));
    std::vector<khy::HitEvent> all;
    Combatant::State afterHit = Combatant::State::Idle;
    for (int i = 0; i < 60; ++i) {
        const auto& e = world.step(1.0f / 60.0f);
        if (!e.empty() && all.empty()) afterHit = world.get(a).state();
        all.insert(all.end(), e.begin(), e.end());
    }
    ASSERT_EQ(all.size(), 1u);
    EXPECT_TRUE(all[0].stuck);
    EXPECT_FALSE(all[0].cutThrough);
    EXPECT_NEAR(all[0].absorbed, all[0].energy, 1e-4f);
    EXPECT_NEAR(glm::length(all[0].bladeBack), 10.0f, 1e-3f); // all of it
    EXPECT_EQ(afterHit, Combatant::State::Stunned);           // pulling it out
    EXPECT_GT(world.get(b).health(), 0.0f);
}

TEST(BladeResistance, WithoutABladeMassThereIsNoResistance) {
    const khy::HitboxSet set = person();
    Combatant attacker(1, 0, CombatStats::fighter()), target(2, 1, CombatStats::fighter());
    target.setParts(set);
    AttackDesc a = swordCut();
    a.bladeMass = 0.0f;
    ASSERT_TRUE(attacker.attack(a));
    const khy::HurtBox chest = boxOf(set, "chest", { 0, 1.0f, -1 }, { 0, 1.4f, -1 }, 0.15f);
    const khy::HitEvent e = target.receive(attacker, a, { 0, 1.2f, -1 }, &chest);
    EXPECT_FALSE(e.stuck);
    EXPECT_FALSE(e.cutThrough);
    EXPECT_FLOAT_EQ(e.energy, 0.0f);
    EXPECT_EQ(glm::length(e.bladeBack), 0.0f);
}

TEST(Bleeding, ACutLimbBleedsUntilItDiesWithAnEventOfItsOwn) {
    khy::CombatWorld world;
    const khy::CombatantId a = world.add(0, CombatStats::fighter()), b = world.add(1, CombatStats::fighter());
    world.get(a).place({ 0, 0, 0 }, { 0, 0, -1 });
    world.get(b).place({ 0, 0, -3 }, { 0, 0, 1 });
    const khy::HitboxSet set = person();
    world.get(b).setParts(set);
    world.get(b).stats().bleed = 30.0f; // 3 s from 90 health
    const AttackDesc cut = swordCut();
    ASSERT_TRUE(world.get(a).attack(cut));
    const khy::HurtBox hand = boxOf(set, "right hand", { 0.3f, 1.1f, -3 }, { 0.3f, 1.2f, -3 }, 0.04f);
    const khy::HitEvent first = world.get(b).receive(world.get(a), cut, { 0.3f, 1.15f, -3 }, &hand);
    ASSERT_TRUE(first.severed);
    EXPECT_FLOAT_EQ(world.get(b).health(), 90.0f);
    std::vector<khy::HitEvent> all;
    for (int i = 0; i < 120; ++i) {
        const auto& e = world.step(1.0f / 60.0f);
        all.insert(all.end(), e.begin(), e.end());
    }
    EXPECT_TRUE(world.get(b).alive());
    EXPECT_NEAR(world.get(b).health(), 30.0f, 1.0f); // 2 s at 30 a second
    for (int i = 0; i < 120; ++i) {
        const auto& e = world.step(1.0f / 60.0f);
        all.insert(all.end(), e.begin(), e.end());
    }
    EXPECT_FALSE(world.get(b).alive());
    ASSERT_EQ(all.size(), 1u);
    EXPECT_TRUE(all[0].bled);
    EXPECT_EQ(all[0].outcome, HitOutcome::Killed);
    EXPECT_EQ(all[0].attacker, a);
    EXPECT_EQ(all[0].target, b);
    EXPECT_EQ(all[0].attack, "bleeding");
}
