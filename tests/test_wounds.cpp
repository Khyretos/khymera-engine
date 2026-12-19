// Vital points and wounds (khy/Wounds.h, task 186): a thrust into the neck kills, an edge takes a limb off, a lost
// weapon arm drops the weapon, a lost leg crawls, a hurt fighter holds its wound, and the enemy mind answers each.
#include "khy/Combat.h"
#include "khy/EnemyBrain.h"
#include "khy/Wounds.h"

#include <gtest/gtest.h>

#include <vector>

namespace {

using khy::AttackDesc;
using khy::Combatant;
using khy::CombatStats;
using khy::HitOutcome;
using khy::Limb;
using khy::StrikeCut;

// A person's parts by the names hitboxesFromBodyShape gives (the capsules' places don't matter to the wounds).
khy::HitboxSet person() {
    khy::HitboxSet set;
    for (const char* name : { "chest", "neck", "head", "left upper arm", "left forearm", "left hand", "right upper arm",
                              "right forearm", "right hand", "left thigh", "left calf", "right thigh", "right calf" }) {
        khy::BoneCapsule c;
        c.name = name;
        set.capsules.push_back(c);
    }
    khy::applyWoundDefaults(set);
    return set;
}

int part(const khy::HitboxSet& set, const char* name) { return set.find(name); }

// The hurt box of `index` (its scales 1, so the damage is the attack's).
khy::HurtBox box(int index) {
    khy::HurtBox h;
    h.part = index;
    h.shape = khy::Capsule{ glm::vec3(0, 1.0f, -1), glm::vec3(0, 1.2f, -1), 0.1f };
    return h;
}

// An attacker and a target a metre apart; the attacker's blade meets flesh with `cut`.
struct Fight {
    Combatant attacker{ 1, 0, CombatStats::fighter() };
    Combatant target{ 2, 1, CombatStats::fighter() };
    khy::HitboxSet set = person();
    explicit Fight(StrikeCut cut, bool wounds = true) {
        attacker.place({ 0, 0, 0 }, { 0, 0, -1 });
        target.place({ 0, 0, -1 }, { 0, 0, 1 });
        attacker.setStrikeCut(cut);
        if (wounds) target.setParts(set);
    }
    khy::HitEvent hit(const char* name, float damage) {
        AttackDesc a = AttackDesc::light();
        a.damage = damage;
        a.poiseDamage = 0.0f; // no knockdowns from poise: only the wounds decide
        const khy::HurtBox h = box(part(set, name));
        return target.receive(attacker, a, glm::vec3(0, 1.1f, -1), &h);
    }
};

} // namespace

TEST(Wounds, LimbsAreKnownByTheirNamesOnBothRigs) {
    int depth = -1;
    EXPECT_EQ(khy::limbOf("neck", &depth), Limb::Head);
    EXPECT_EQ(depth, 0);
    EXPECT_EQ(khy::limbOf("head", &depth), Limb::Head);
    EXPECT_EQ(depth, 1);
    EXPECT_EQ(khy::limbOf("left upper arm", &depth), Limb::ArmLeft);
    EXPECT_EQ(depth, 0);
    EXPECT_EQ(khy::limbOf("right forearm", &depth), Limb::ArmRight);
    EXPECT_EQ(depth, 1);
    EXPECT_EQ(khy::limbOf("right hand", &depth), Limb::ArmRight);
    EXPECT_EQ(depth, 2);
    // The ragdoll's body names (buildHumanoidRagdoll).
    EXPECT_EQ(khy::limbOf("upperarm_l", &depth), Limb::ArmLeft);
    EXPECT_EQ(depth, 0);
    EXPECT_EQ(khy::limbOf("lowerarm_r", &depth), Limb::ArmRight);
    EXPECT_EQ(depth, 1);
    EXPECT_EQ(khy::limbOf("thigh_l", &depth), Limb::LegLeft);
    EXPECT_EQ(depth, 0);
    EXPECT_EQ(khy::limbOf("calf_r", &depth), Limb::LegRight);
    EXPECT_EQ(depth, 1);
    // The body and a tail are no limb.
    EXPECT_EQ(khy::limbOf("chest"), Limb::None);
    EXPECT_EQ(khy::limbOf("upper chest"), Limb::None);
    EXPECT_EQ(khy::limbOf("tail_2"), Limb::None);
}

TEST(Wounds, DefaultsMakeTheHeadAndNeckVitalAndTheLimbsCuttable) {
    const khy::HitboxSet set = person();
    const auto& c = set.capsules;
    EXPECT_TRUE(c[static_cast<size_t>(part(set, "neck"))].vital);
    EXPECT_TRUE(c[static_cast<size_t>(part(set, "head"))].vital);
    EXPECT_GT(c[static_cast<size_t>(part(set, "neck"))].severHealth, 0.0f);
    EXPECT_FLOAT_EQ(c[static_cast<size_t>(part(set, "head"))].severHealth, 0.0f); // it comes off at the neck
    EXPECT_GT(c[static_cast<size_t>(part(set, "right forearm"))].severHealth, 0.0f);
    EXPECT_GT(c[static_cast<size_t>(part(set, "left thigh"))].severHealth, 0.0f);
    EXPECT_FALSE(c[static_cast<size_t>(part(set, "chest"))].vital);
    EXPECT_FLOAT_EQ(c[static_cast<size_t>(part(set, "chest"))].severHealth, 0.0f);
}

TEST(Wounds, AThrustIntoTheNeckOrHeadKillsAtOnce) {
    for (const char* where : { "neck", "head" }) {
        Fight f(StrikeCut::Point);
        const khy::HitEvent e = f.hit(where, 10.0f);
        EXPECT_EQ(e.outcome, HitOutcome::Killed) << where;
        EXPECT_TRUE(e.vital) << where;
        EXPECT_EQ(e.cut, StrikeCut::Point);
        EXPECT_FALSE(f.target.alive());
    }
    // A cut or a blow of the same weight there only hurts.
    for (StrikeCut cut : { StrikeCut::Edge, StrikeCut::Blunt }) {
        Fight f(cut);
        const khy::HitEvent e = f.hit("neck", 10.0f);
        EXPECT_NE(e.outcome, HitOutcome::Killed);
        EXPECT_FALSE(e.vital);
        EXPECT_FLOAT_EQ(f.target.health(), 90.0f);
    }
    // A thrust into the chest is no vital point.
    Fight f(StrikeCut::Point);
    EXPECT_NE(f.hit("chest", 10.0f).outcome, HitOutcome::Killed);
}

TEST(Wounds, OnlyAnEdgeCutsAnArmOffAndTheWeaponArmDropsTheWeapon) {
    // Blows never cut, however many.
    Fight blunt(StrikeCut::Blunt);
    for (int i = 0; i < 6; ++i) EXPECT_FALSE(blunt.hit("right forearm", 10.0f).severed);
    EXPECT_TRUE(blunt.target.wounds().armed());

    Fight f(StrikeCut::Edge);
    const int forearm = part(f.set, "right forearm"), hand = part(f.set, "right hand"), upper = part(f.set, "right upper arm");
    EXPECT_FALSE(f.hit("right forearm", 10.0f).severed);
    EXPECT_FALSE(f.hit("right forearm", 10.0f).severed);
    const khy::HitEvent e = f.hit("right forearm", 10.0f); // 30: the forearm's default
    EXPECT_TRUE(e.severed);
    EXPECT_EQ(e.limb, Limb::ArmRight);
    EXPECT_TRUE(e.dropsWeapon);
    EXPECT_TRUE(e.pain);
    EXPECT_EQ(e.outcome, HitOutcome::Hit);
    // The forearm takes the hand with it; the upper arm stays.
    const khy::Wounds& w = f.target.wounds();
    EXPECT_TRUE(w.off(forearm));
    EXPECT_TRUE(w.off(hand));
    EXPECT_FALSE(w.off(upper));
    EXPECT_EQ(w.limbsOff(), 1);
    EXPECT_FALSE(w.armed());
    // In pain for painTime, and it never swings again.
    EXPECT_EQ(f.target.state(), Combatant::State::Stunned);
    EXPECT_FLOAT_EQ(f.target.stateLength(), f.target.stats().painTime);
    for (int i = 0; i < 200; ++i) f.target.update(1.0f / 60.0f);
    EXPECT_EQ(f.target.state(), Combatant::State::Idle);
    EXPECT_FALSE(f.target.attack(AttackDesc::light()));
    // The parts that are off are no longer hit.
    f.target.setHurtBoxes({ box(forearm), box(hand), box(upper) });
    ASSERT_EQ(f.target.hurtBoxes().size(), 1u);
    EXPECT_EQ(f.target.hurtBoxes()[0].part, upper);
    // And a hit on a part that is off does nothing more.
    EXPECT_FALSE(f.hit("right forearm", 50.0f).severed);
}

TEST(Wounds, ALeftHandedFighterDropsItsWeaponWithTheLeftArm) {
    Fight f(StrikeCut::Edge);
    f.target.stats().leftHanded = true;
    const khy::HitEvent right = f.hit("right hand", 20.0f);
    EXPECT_TRUE(right.severed);
    EXPECT_TRUE(right.pain);
    EXPECT_FALSE(right.dropsWeapon);
    EXPECT_TRUE(f.target.wounds().armed());
    const khy::HitEvent left = f.hit("left hand", 20.0f);
    EXPECT_TRUE(left.severed);
    EXPECT_TRUE(left.dropsWeapon);
    EXPECT_FALSE(f.target.wounds().armed());
}

TEST(Wounds, ALegOffPutsItDownForGoodAndItCrawls) {
    Fight f(StrikeCut::Edge);
    EXPECT_FALSE(f.hit("left thigh", 30.0f).severed);
    const khy::HitEvent e = f.hit("left thigh", 30.0f); // 60: the thigh's default
    EXPECT_TRUE(e.severed);
    EXPECT_TRUE(e.crawls);
    EXPECT_EQ(e.limb, Limb::LegLeft);
    EXPECT_EQ(e.outcome, HitOutcome::Knockdown);
    EXPECT_TRUE(f.target.wounds().off(part(f.set, "left calf")));
    EXPECT_TRUE(f.target.wounds().crawling());
    // Once the knockdown is over it does not stand up: it crawls, and stays crawling.
    for (int i = 0; i < 240; ++i) f.target.update(1.0f / 60.0f);
    EXPECT_EQ(f.target.state(), Combatant::State::Crawling);
    f.target.getUp();
    f.target.stun(1.0f);
    EXPECT_EQ(f.target.state(), Combatant::State::Crawling);
    EXPECT_FALSE(f.target.canAct());
    EXPECT_FALSE(f.target.dodge());
    // It can still be hit (finished off), and the other leg is no second fall.
    const khy::HitEvent again = f.hit("right calf", 45.0f);
    EXPECT_TRUE(again.severed);
    EXPECT_FALSE(again.crawls);
    EXPECT_EQ(f.target.state(), Combatant::State::Dead); // 60 + 45 of its 100
    // A new round puts the limbs back.
    f.target.reset();
    EXPECT_EQ(f.target.state(), Combatant::State::Idle);
    EXPECT_EQ(f.target.wounds().limbsOff(), 0);
    EXPECT_TRUE(f.target.wounds().armed());
}

TEST(Wounds, TheNeckCutThroughTakesTheHeadAndKills) {
    Fight f(StrikeCut::Edge);
    EXPECT_FALSE(f.hit("neck", 25.0f).severed);
    EXPECT_FLOAT_EQ(f.target.health(), 75.0f);
    const khy::HitEvent e = f.hit("neck", 25.0f); // 50 of the neck's 45
    EXPECT_TRUE(e.severed);
    EXPECT_TRUE(e.vital);
    EXPECT_EQ(e.limb, Limb::Head);
    EXPECT_EQ(e.outcome, HitOutcome::Killed);
    EXPECT_TRUE(f.target.wounds().off(part(f.set, "head")));
}

TEST(Wounds, BelowHalfItsHealthItHoldsThePartHitMost) {
    Fight f(StrikeCut::Blunt);
    f.hit("left thigh", 15.0f);
    EXPECT_FALSE(f.target.holdsWound());
    f.hit("chest", 20.0f);
    f.hit("chest", 20.0f);
    EXPECT_FLOAT_EQ(f.target.health(), 45.0f);
    EXPECT_TRUE(f.target.holdsWound());
    EXPECT_EQ(f.target.woundPart(), part(f.set, "chest"));
    // Not while it is down or dead.
    f.hit("chest", 60.0f);
    EXPECT_FALSE(f.target.holdsWound());
}

TEST(Wounds, WithoutWoundPartsAndWithBluntBlowsNothingChanges) {
    // No setParts: an edged thrust into the "neck" box is a plain hit.
    Fight f(StrikeCut::Point, false);
    const khy::HitEvent e = f.hit("neck", 10.0f);
    EXPECT_EQ(e.outcome, HitOutcome::Hit);
    EXPECT_FALSE(e.vital);
    EXPECT_FALSE(e.severed);
    EXPECT_FLOAT_EQ(f.target.health(), 90.0f);
    // The presets are blunt.
    EXPECT_EQ(AttackDesc::light().cut, StrikeCut::Blunt);
    EXPECT_EQ(AttackDesc::heavy().cut, StrikeCut::Blunt);
    // clearStrikeCut goes back to the attack's own.
    Combatant c(3, 0, CombatStats::fighter());
    c.setStrikeCut(StrikeCut::Edge);
    EXPECT_EQ(c.strikeCut(), StrikeCut::Edge);
    c.clearStrikeCut();
    EXPECT_EQ(c.strikeCut(), StrikeCut::Blunt);
}

TEST(Wounds, AThrustLandsOnTheNeckThroughTheCombatWorld) {
    khy::CombatWorld world;
    const khy::CombatantId a = world.add(0, CombatStats::fighter()), b = world.add(1, CombatStats::fighter());
    world.get(a).place({ 0, 0, 0 }, { 0, 0, -1 });
    world.get(b).place({ 0, 0, -1 }, { 0, 0, 1 });
    const khy::HitboxSet set = person();
    world.get(b).setParts(set);
    // Only the neck is there to hit, round the strike sphere's height (1.25 m, 1 m in front).
    khy::HurtBox neck = box(set.find("neck"));
    neck.shape = khy::Capsule{ glm::vec3(0, 1.4f, -1), glm::vec3(0, 1.55f, -1), 0.06f };
    neck.zone = khy::BodyZone::Head;
    world.get(b).setHurtBoxes({ neck });
    AttackDesc thrust = AttackDesc::light();
    thrust.from = khy::SwingFrom::Thrust;
    thrust.cut = StrikeCut::Point;
    ASSERT_TRUE(world.get(a).attack(thrust));
    std::vector<khy::HitEvent> all;
    for (int i = 0; i < 60; ++i) {
        const auto& e = world.step(1.0f / 60.0f);
        all.insert(all.end(), e.begin(), e.end());
    }
    ASSERT_EQ(all.size(), 1u);
    EXPECT_EQ(all[0].outcome, HitOutcome::Killed);
    EXPECT_TRUE(all[0].vital);
    EXPECT_EQ(all[0].part, set.find("neck"));
}

TEST(Wounds, TheEnemyScreamsAtALostLimbAndFleesWithoutItsWeapon) {
    using namespace khy::enemy;
    Brain b;
    Senses s;
    s.hasTarget = true;
    s.targetFeet = glm::vec3(0, 0, 2);
    s.targetFacing = glm::vec3(0, 0, -1);
    for (int i = 0; i < 40; ++i) b.think(s, 0.05f); // it has seen the target and comes for it
    EXPECT_NE(b.mode(), Mode::Patrol);
    const float before = b.morale();
    s.limbsOff = 1;
    s.armed = false;
    const Decision d = b.think(s, 0.05f);
    EXPECT_TRUE(d.wounded);
    EXPECT_EQ(d.mode, Mode::Wounded);
    EXPECT_LT(b.morale(), before - 0.4f);
    // After holding the stump it runs, away from the target.
    Decision run;
    for (int i = 0; i < 40; ++i) run = b.think(s, 0.05f);
    EXPECT_EQ(run.mode, Mode::Flee);
    EXPECT_LT(run.velocity.z, 0.0f);
    // Out of sight it cowers, and without its weapon it does not come back, however long it rests.
    s.targetFeet = glm::vec3(0, 0, 40);
    for (int i = 0; i < 2000; ++i) b.think(s, 0.05f);
    EXPECT_EQ(b.mode(), Mode::Cower);
}

TEST(Wounds, TheEnemyWithoutALegCrawlsAway) {
    using namespace khy::enemy;
    Brain b;
    Senses s;
    s.hasTarget = true;
    s.targetFeet = glm::vec3(0, 0, 2);
    s.limbsOff = 1;
    s.crawling = true;
    const Decision d = b.think(s, 0.05f);
    EXPECT_EQ(d.mode, Mode::Crawl);
    EXPECT_TRUE(d.wounded);
    EXPECT_NEAR(glm::length(d.velocity), b.personality().crawlSpeed, 1e-4f);
    EXPECT_LT(d.velocity.z, 0.0f);
    EXPECT_EQ(d.action, Decision::Action::None);
    const Decision next = b.think(s, 0.05f);
    EXPECT_EQ(next.mode, Mode::Crawl);
    EXPECT_FALSE(next.wounded);
    EXPECT_STREQ(modeName(Mode::Crawl), "crawl");
}
