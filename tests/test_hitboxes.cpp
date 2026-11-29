#include "khy/Combat.h"
#include "khy/Hitboxes.h"

#include "RagdollTestRigs.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace {

using khy::Capsule;

constexpr float kDt = 1.0f / 60.0f;

TEST(Hitboxes, ClosestPointsOfCrossingParallelAndDegenerateSegments) {
    glm::vec3 c1, c2;
    // Crossing at right angles, 1 apart in z.
    EXPECT_NEAR(khy::closestSegmentPoints({ -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 1 }, { 0, 1, 1 }, c1, c2), 1.0f, 1e-6f);
    EXPECT_NEAR(glm::length(c1 - glm::vec3(0, 0, 0)), 0.0f, 1e-6f);
    EXPECT_NEAR(glm::length(c2 - glm::vec3(0, 0, 1)), 0.0f, 1e-6f);
    // Past the ends: the end points.
    EXPECT_NEAR(khy::closestSegmentPoints({ 0, 0, 0 }, { 1, 0, 0 }, { 3, 0, 0 }, { 4, 0, 0 }, c1, c2), 4.0f, 1e-6f);
    // Parallel, 0.5 apart.
    EXPECT_NEAR(khy::closestSegmentPoints({ 0, 0, 0 }, { 2, 0, 0 }, { 1, 0.5f, 0 }, { 3, 0.5f, 0 }, c1, c2), 0.25f, 1e-6f);
    // A point against a segment.
    EXPECT_NEAR(khy::closestSegmentPoints({ 0, 1, 0 }, { 0, 1, 0 }, { -1, 0, 0 }, { 1, 0, 0 }, c1, c2), 1.0f, 1e-6f);
}

TEST(Hitboxes, CapsuleGapAndContactPoint) {
    const Capsule arm{ { 0, 0, 0 }, { 0, 1, 0 }, 0.1f };
    const Capsule fist{ { 0.25f, 0.5f, 0 }, { 0.35f, 0.5f, 0 }, 0.1f };
    glm::vec3 p;
    EXPECT_NEAR(khy::capsuleGap(arm, fist, &p), 0.05f, 1e-5f);
    EXPECT_FALSE(khy::capsulesTouch(arm, fist));
    EXPECT_NEAR(p.x, 0.125f, 1e-5f); // halfway between the surfaces at 0.1 and 0.15
    EXPECT_NEAR(p.y, 0.5f, 1e-5f);
    const Capsule closer{ { 0.15f, 0.5f, 0 }, { 0.35f, 0.5f, 0 }, 0.1f };
    EXPECT_TRUE(khy::capsulesTouch(arm, closer));
}

TEST(Hitboxes, SweepCatchesABladeThatSkipsOverAThinArmBetweenSteps) {
    // A 4 cm arm at x = 0; a 2 cm blade from x = -0.3 to x = +0.3 in one step.
    const Capsule arm{ { 0, 0, 0 }, { 0, 1, 0 }, 0.04f };
    const Capsule from{ { -0.3f, 0.5f, -0.5f }, { -0.3f, 0.5f, 0.5f }, 0.02f };
    const Capsule to{ { 0.3f, 0.5f, -0.5f }, { 0.3f, 0.5f, 0.5f }, 0.02f };
    EXPECT_FALSE(khy::capsulesTouch(from, arm));
    EXPECT_FALSE(khy::capsulesTouch(to, arm)); // one test per step misses it
    const int steps = khy::sweepSteps(from, to, arm.radius); // 0.6 m in 6 cm steps
    EXPECT_GE(steps, 10);
    EXPECT_LE(steps, 11);
    const khy::SweepHit hit = khy::sweepCapsule(from, to, arm);
    ASSERT_TRUE(hit.hit);
    EXPECT_NEAR(hit.when, 0.5f, 0.11f);
    EXPECT_NEAR(hit.point.y, 0.5f, 1e-4f);
    // Still: one test.
    EXPECT_EQ(khy::sweepSteps(to, to, arm.radius), 1);
    EXPECT_FALSE(khy::sweepCapsule(to, to, arm).hit);
}

TEST(Hitboxes, HumanoidGetsElevenCapsulesThatFollowTheBones) {
    const khy::ModelData m = khy_test::humanoidSkeleton();
    const std::vector<glm::mat4> rest = khy::computeRestPose(m);
    const khy::RagdollDesc rd = khy::buildHumanoidRagdoll(m, rest);
    const khy::HitboxSet set = khy::hitboxesFromRagdoll(m, rest, rd);
    ASSERT_EQ(set.capsules.size(), 11u);
    ASSERT_GE(set.find("head"), 0);
    EXPECT_EQ(set.capsules[static_cast<size_t>(set.find("head"))].zone, khy::BodyZone::Head);
    EXPECT_EQ(set.capsules[static_cast<size_t>(set.find("lowerarm_l"))].zone, khy::BodyZone::Arm);
    EXPECT_EQ(set.capsules[static_cast<size_t>(set.find("calf_r"))].zone, khy::BodyZone::Leg);
    EXPECT_EQ(set.capsules[static_cast<size_t>(set.find("torso"))].zone, khy::BodyZone::Body);

    // At rest, each capsule's middle is its ragdoll box's centre.
    std::vector<khy::HurtBox> hurt;
    khy::placeHitboxes(set, glm::mat4(1.0f), rest, hurt);
    ASSERT_EQ(hurt.size(), 11u);
    for (const khy::HurtBox& h : hurt) {
        const khy::RagdollBody& body = rd.bodies[static_cast<size_t>(rd.findBody(set.capsules[static_cast<size_t>(h.part)].name))];
        EXPECT_NEAR(glm::length((h.shape.a + h.shape.b) * 0.5f - glm::vec3(body.transform[3])), 0.0f, 1e-4f) << body.name;
    }

    // Placed somewhere else, twice the size: moved and scaled with it.
    const glm::mat4 instance = glm::scale(glm::translate(glm::mat4(1.0f), { 5, 0, 2 }), glm::vec3(2.0f));
    std::vector<khy::HurtBox> moved;
    khy::placeHitboxes(set, instance, rest, moved);
    for (size_t i = 0; i < hurt.size(); ++i) {
        EXPECT_NEAR(glm::length(moved[i].shape.a - glm::vec3(instance * glm::vec4(hurt[i].shape.a, 1.0f))), 0.0f, 1e-4f);
        EXPECT_NEAR(moved[i].shape.radius, hurt[i].shape.radius * 2.0f, 1e-5f);
    }

    // The arm follows the pose: lower the left arm's chain 90 degrees at the shoulder.
    std::vector<glm::mat4> posed = rest;
    const int shoulder = khy::findRagdollBone(m, "UpperArm_L");
    const glm::vec3 pivot(rest[static_cast<size_t>(shoulder)][3]);
    const glm::mat4 drop = glm::translate(glm::mat4(1.0f), pivot) * glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0, 0, 1)) *
                           glm::translate(glm::mat4(1.0f), -pivot);
    for (const char* b : { "UpperArm_L", "lowerarm_l", "Hand_L", "finger_01_l" }) {
        const int i = khy::findRagdollBone(m, b);
        posed[static_cast<size_t>(i)] = drop * rest[static_cast<size_t>(i)];
    }
    std::vector<khy::HurtBox> down;
    khy::placeHitboxes(set, glm::mat4(1.0f), posed, down);
    const khy::Capsule& fore = down[static_cast<size_t>(set.find("lowerarm_l"))].shape;
    EXPECT_NEAR(fore.a.x, pivot.x, 0.02f); // hanging straight down from the shoulder
    EXPECT_LT(std::max(fore.a.y, fore.b.y), pivot.y - 0.2f);
}

TEST(Hitboxes, QuadrupedTailIsOneCapsulePerBone) {
    const khy::ModelData m = khy_test::quadrupedSkeleton();
    const std::vector<glm::mat4> rest = khy::computeRestPose(m);
    const khy::RagdollDesc rd = khy::buildQuadrupedRagdoll(m, rest);
    ASSERT_FALSE(rd.bodies.empty());
    const khy::HitboxSet set = khy::hitboxesFromRagdoll(m, rest, rd);
    int tails = 0;
    for (const khy::BoneCapsule& c : set.capsules) tails += c.zone == khy::BodyZone::Tail;
    EXPECT_EQ(tails, 4);
    EXPECT_EQ(set.capsules.size(), rd.bodies.size() - 1 + 4);
    // Tail 1 runs from Tail1 to Tail2.
    std::vector<khy::HurtBox> hurt;
    khy::placeHitboxes(set, glm::mat4(1.0f), rest, hurt);
    const khy::Capsule& t1 = hurt[static_cast<size_t>(set.find("tail_1"))].shape;
    EXPECT_NEAR(glm::length(t1.a - glm::vec3(0, 4.79f, -2.68f)), 0.0f, 1e-3f);
    EXPECT_NEAR(glm::length(t1.b - glm::vec3(0, 4.76f, -3.52f)), 0.0f, 1e-3f);
}

TEST(Hitboxes, FistVolumeSitsPastTheHand) {
    const khy::ModelData m = khy_test::humanoidSkeleton();
    const std::vector<glm::mat4> rest = khy::computeRestPose(m);
    const khy::StrikeVolume fist = khy::limbEndVolume(m, rest, "fist_l", "lowerarm_l", "Hand_L", 0.05f, 0.4f);
    ASSERT_GE(fist.bone, 0);
    const khy::Capsule c = khy::placeStrike(fist, glm::mat4(1.0f), rest);
    const glm::vec3 hand(rest[static_cast<size_t>(fist.bone)][3]);
    EXPECT_NEAR(glm::length(c.a - hand), 0.0f, 1e-5f);
    EXPECT_NEAR(c.b.x - hand.x, 0.25f * 0.4f, 1e-5f); // the forearm is 0.25 long, out along +x
    EXPECT_LT(khy::limbEndVolume(m, rest, "x", "nope", "Hand_L", 0.05f).bone, 0);
}

// ---- in khy::CombatWorld

struct Ring {
    khy::CombatWorld world;
    khy::CombatantId a, b;
    Ring() {
        a = world.add(0, khy::CombatStats::fighter());
        b = world.add(1, khy::CombatStats::fighter());
        world.get(a).place({ 0, 0, 0 }, { 0, 0, -1 });
        world.get(b).place({ 0, 0, -1 }, { 0, 0, 1 });
    }
    // Into the active phase.
    void windUp(const khy::AttackDesc& atk) {
        ASSERT_TRUE(world.get(a).attack(atk));
        for (int i = 0; i < 200 && world.get(a).state() != khy::Combatant::State::Active; ++i) EXPECT_TRUE(world.step(kDt).empty());
        ASSERT_EQ(world.get(a).state(), khy::Combatant::State::Active);
    }
};

// b's only hurt box: a thin left forearm held out to b's side at x = 0.4.
std::vector<khy::HurtBox> forearmOnly() {
    khy::HurtBox h;
    h.shape = { { 0.4f, 1.2f, -1.0f }, { 0.4f, 1.5f, -1.0f }, 0.04f };
    h.zone = khy::BodyZone::Arm;
    h.part = 3;
    return { h };
}

TEST(Hitboxes, ASweptStrikeLandsOnThePartItCrosses) {
    Ring r;
    r.world.get(r.b).setHurtBoxes(forearmOnly());
    khy::Combatant& a = r.world.get(r.a);
    // A fist that crosses the forearm between two steps without touching it at either.
    a.setStrikeVolumes({ { { 0.2f, 1.3f, -1.0f }, { 0.25f, 1.3f, -1.0f }, 0.03f } });
    r.windUp(khy::AttackDesc::light());
    a.setStrikeVolumes({ { { 0.55f, 1.3f, -1.0f }, { 0.6f, 1.3f, -1.0f }, 0.03f } });
    const std::vector<khy::HitEvent> e = r.world.step(kDt);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_EQ(e[0].target, r.b);
    EXPECT_EQ(e[0].zone, khy::BodyZone::Arm);
    EXPECT_EQ(e[0].part, 3);
    EXPECT_NEAR(e[0].point.x, 0.4f, 0.04f);
    ASSERT_EQ(r.world.sweepsLastStep().size(), 1u);
    EXPECT_GT(r.world.capsuleTestsLastStep(), 1u);
}

TEST(Hitboxes, AStrikeBesideTheBodyPartsMisses) {
    // The same swing on the other side: it would land on the old upright
    // capsule (0.35 m wide), but b's only hurt box is the forearm.
    Ring r;
    r.world.get(r.b).setHurtBoxes(forearmOnly());
    khy::Combatant& a = r.world.get(r.a);
    a.setStrikeVolumes({ { { 0.1f, 1.3f, -1.0f }, { 0.12f, 1.3f, -1.0f }, 0.03f } });
    r.windUp(khy::AttackDesc::light());
    for (int i = 0; i < 5; ++i) {
        a.setStrikeVolumes({ { { -0.3f + 0.1f * static_cast<float>(i), 1.3f, -1.0f }, { -0.28f + 0.1f * static_cast<float>(i), 1.3f, -1.0f }, 0.03f } });
        EXPECT_TRUE(r.world.step(kDt).empty());
    }
    // Without hurt boxes the upright capsule takes it.
    r.world.get(r.b).clearHurtBoxes();
    a.setStrikeVolumes({ { { 0.1f, 1.3f, -1.0f }, { 0.12f, 1.3f, -1.0f }, 0.03f } });
    const std::vector<khy::HitEvent> e = r.world.step(kDt);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_EQ(e[0].zone, khy::BodyZone::Body);
    EXPECT_EQ(e[0].part, -1);
}

TEST(Hitboxes, ASingleTargetSwingHitsWhoeverItTouchesFirst) {
    // c stands nearer, but the swing comes round to b first.
    khy::CombatWorld w;
    const khy::CombatantId a = w.add(0), b = w.add(1), c = w.add(1);
    w.get(a).place({ 0, 0, 0 }, { 0, 0, -1 });
    w.get(b).place({ -0.8f, 0, -0.6f }, { 1, 0, 0 });
    w.get(c).place({ 0.5f, 0, -0.5f }, { -1, 0, 0 });
    khy::Combatant& at = w.get(a);
    at.setStrikeVolumes({ { { -1.3f, 1.2f, 0.0f }, { -1.3f, 1.2f, -1.0f }, 0.03f } }); // a blade held forward
    ASSERT_TRUE(at.attack(khy::AttackDesc::light()));
    for (int i = 0; i < 200 && at.state() != khy::Combatant::State::Active; ++i) w.step(kDt);
    // One step sweeps it from the far left to the far right through both.
    at.setStrikeVolumes({ { { 1.3f, 1.2f, 0.0f }, { 1.3f, 1.2f, -1.0f }, 0.03f } });
    const std::vector<khy::HitEvent> e = w.step(kDt);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_EQ(e[0].target, b);
}

TEST(Hitboxes, ANewSetOfVolumesStartsWithoutMotion) {
    khy::Combatant c(1, 0, khy::CombatStats{});
    c.setStrikeVolumes({ { { 0, 0, 0 }, { 1, 0, 0 }, 0.1f } });
    ASSERT_EQ(c.strikeVolumesBefore().size(), 1u);
    EXPECT_EQ(c.strikeVolumesBefore()[0].a, c.strikeVolumes()[0].a);
    c.setStrikeVolumes({ { { 0, 1, 0 }, { 1, 1, 0 }, 0.1f } });
    EXPECT_EQ(c.strikeVolumesBefore()[0].a, glm::vec3(0, 0, 0));
    EXPECT_EQ(c.strikeVolumes()[0].a, glm::vec3(0, 1, 0));
    c.setStrikeVolumes({ { { 5, 0, 0 }, { 6, 0, 0 }, 0.1f }, { { 0, 0, 0 }, { 0, 1, 0 }, 0.1f } });
    EXPECT_EQ(c.strikeVolumesBefore()[0].a, glm::vec3(5, 0, 0));
    c.clearStrikeVolumes();
    EXPECT_FALSE(c.hasStrikeVolumes());
}

} // namespace

namespace {

TEST(Hitboxes, APersonFromItsBodyShapeHasSixteenZonedCapsules) {
    const khy::ModelData m = khy_test::humanoidSkeleton();
    const khy::BodyShape body = khy::BodyShape::fit(m); // no mesh: from the bones' proportions
    ASSERT_TRUE(body.valid());
    const khy::HitboxSet set = khy::hitboxesFromBodyShape(body);
    ASSERT_EQ(set.capsules.size(), body.parts().size());
    int head = 0, arms = 0, legs = 0;
    for (const khy::BoneCapsule& c : set.capsules) {
        head += c.zone == khy::BodyZone::Head;
        arms += c.zone == khy::BodyZone::Arm;
        legs += c.zone == khy::BodyZone::Leg;
    }
    EXPECT_EQ(head, 2); // neck and head
    EXPECT_EQ(arms, 6); // upper arms, forearms, hands
    EXPECT_EQ(legs, 4);
    // Placed, they are BodyShape's own posed capsules.
    const std::vector<glm::mat4> rest = khy::computeRestPose(m);
    std::vector<khy::HurtBox> hurt;
    khy::placeHitboxes(set, glm::mat4(1.0f), rest, hurt);
    const std::vector<khy::Capsule> posed = body.posed(rest);
    ASSERT_EQ(hurt.size(), posed.size());
    for (size_t i = 0; i < posed.size(); ++i) {
        EXPECT_NEAR(glm::length(hurt[i].shape.a - posed[i].a), 0.0f, 1e-5f);
        EXPECT_NEAR(hurt[i].shape.radius, posed[i].radius, 1e-6f);
    }
}

} // namespace

namespace {

// A clip where "hand" goes out along +z and back: 0 m at frame 0, 0.5 m
// at frame 10, 0 at frame 20 (30 frames a second). `hold`: it stays out
// from frame 10 on instead.
khy::ModelData punchClip(bool hold = false) {
    khy::ModelData m;
    khy::ModelBone root, hand;
    root.name = "root";
    hand.name = "hand";
    hand.parent = 0;
    hand.localRest = glm::translate(glm::mat4(1.0f), { 0, 1, 0 });
    m.bones = { root, hand };
    khy::ModelAnimation a;
    a.name = "punch";
    a.sampleRate = 30.0f;
    a.duration = 20.0f / 30.0f;
    for (int f = 0; f <= 20; ++f) {
        const float z = hold && f >= 10 ? 0.5f : 0.5f * (1.0f - std::abs(static_cast<float>(f) - 10.0f) / 10.0f);
        a.frames.push_back({ glm::mat4(1.0f), glm::translate(glm::mat4(1.0f), { 0, 1, z }) });
    }
    m.animations.push_back(a);
    return m;
}

TEST(Hitboxes, StrikeTimingFindsWhereTheHandIsOut) {
    const khy::ModelData m = punchClip();
    const khy::AnimationSet set(m);
    const khy::StrikeTiming t = khy::strikeTiming(set, 0, m, { 0, 1 }, { 0, 0, 1 }, 0.8f);
    ASSERT_TRUE(t.found);
    EXPECT_EQ(t.bone, 1);
    EXPECT_NEAR(t.reach, 0.5f, 0.01f);
    EXPECT_NEAR(t.peak, 0.5f, 0.04f);
    // Within 80% of the way out: frames 8..12 of 20 (0.1 s past the peak).
    EXPECT_NEAR(t.from, 0.4f, 0.03f);
    EXPECT_NEAR(t.to, 0.6f, 0.03f);
    // A fist held out after the punch has stopped punching: the window
    // still ends soon after the peak, not at the end of the clip.
    const khy::ModelData held = punchClip(true);
    const khy::AnimationSet heldSet(held);
    const khy::StrikeTiming h = khy::strikeTiming(heldSet, 0, held, { 1 }, { 0, 0, 1 }, 0.8f);
    ASSERT_TRUE(h.found);
    EXPECT_NEAR(h.from, 0.4f, 0.03f);
    EXPECT_LT(h.to, 0.7f); // frame 13: 0.1 s past the peak, not frame 20
    // Pointing the other way, nothing strikes.
    EXPECT_FALSE(khy::strikeTiming(set, 0, m, { 1 }, { 0, 0, -1 }).found);
    EXPECT_FALSE(khy::strikeTiming(set, 5, m, { 1 }, { 0, 0, 1 }).found);
}

TEST(Hitboxes, TimeAttackPutsTheActiveWindowWhereTheClipStrikes) {
    khy::AttackDesc a = khy::AttackDesc::light(); // 0.28 + 0.12 + 0.32 = 0.72 s
    a.windows.push_back({ khy::AttackWindowKind::Cancel, 0.36f, 0.72f });
    const khy::AttackDesc t = khy::timeAttack(a, 0.5f, 0.6f, 1.44f);
    EXPECT_NEAR(t.windup, 0.72f, 1e-5f);
    EXPECT_NEAR(t.active, 0.144f, 1e-5f);
    EXPECT_NEAR(t.recovery, 1.44f - 0.72f - 0.144f, 1e-5f);
    EXPECT_NEAR(t.windows[0].from, 0.72f, 1e-5f); // scaled with the move
    // A zero-length window still lasts a step.
    EXPECT_NEAR(khy::timeAttack(a, 0.5f, 0.5f, 0.72f).active, 1.0f / 60.0f, 1e-6f);
}

khy::CombatWorld duelOf(khy::CombatantId& a, khy::CombatantId& b) {
    khy::CombatWorld w;
    a = w.add(0);
    b = w.add(1);
    w.get(a).place({ 0, 0, 0 }, { 0, 0, -1 });
    w.get(b).place({ 0, 0, -1 }, { 0, 0, 1 });
    return w;
}

TEST(Hitboxes, SuperArmorTakesTheHitWithoutFlinching) {
    khy::CombatantId a, b;
    khy::CombatWorld w = duelOf(a, b);
    // b winds up a slow slam with armour through the wind-up; a jabs into it.
    khy::AttackDesc slam = khy::AttackDesc::heavy();
    slam.windup = 1.0f;
    slam.windows.push_back({ khy::AttackWindowKind::SuperArmor, 0.0f, 1.0f });
    ASSERT_TRUE(w.get(b).attack(slam));
    ASSERT_TRUE(w.get(a).attack(khy::AttackDesc::light()));
    std::vector<khy::HitEvent> hits;
    for (int i = 0; i < 40 && hits.empty(); ++i) hits = w.step(kDt);
    ASSERT_EQ(hits.size(), 1u);
    EXPECT_EQ(hits[0].target, b);
    EXPECT_TRUE(hits[0].armored);
    EXPECT_LT(w.get(b).health(), 100.0f);
    EXPECT_EQ(w.get(b).state(), khy::Combatant::State::Windup); // still coming
    EXPECT_TRUE(w.get(b).superArmor());
}

TEST(Hitboxes, InvulnerableFramesLetAHitPassAndCancelWindowsChainAttacks) {
    khy::CombatantId a, b;
    khy::CombatWorld w = duelOf(a, b);
    khy::AttackDesc roll = khy::AttackDesc::light();
    roll.windows.push_back({ khy::AttackWindowKind::Invulnerable, 0.0f, 2.0f });
    roll.reach = -5.0f; // swings at nothing
    ASSERT_TRUE(w.get(b).attack(roll));
    ASSERT_TRUE(w.get(a).attack(khy::AttackDesc::light()));
    for (int i = 0; i < 40; ++i) EXPECT_TRUE(w.step(kDt).empty());

    // A combo: the next attack may start from 0.3 s into this one, not before.
    khy::Combatant c(9, 0, khy::CombatStats{});
    khy::AttackDesc first = khy::AttackDesc::light();
    first.windows.push_back({ khy::AttackWindowKind::Cancel, 0.3f, 0.6f });
    ASSERT_TRUE(c.attack(first));
    for (int i = 0; i < 12; ++i) c.update(kDt); // 0.2 s
    EXPECT_FALSE(c.canAttack());
    EXPECT_FALSE(c.attack(khy::AttackDesc::heavy()));
    for (int i = 0; i < 7; ++i) c.update(kDt); // 0.317 s
    EXPECT_TRUE(c.canAttack());
    ASSERT_TRUE(c.attack(khy::AttackDesc::heavy()));
    EXPECT_EQ(c.currentAttack().name, "heavy");
    EXPECT_EQ(c.state(), khy::Combatant::State::Windup);
    EXPECT_FLOAT_EQ(c.attackTime(), 0.0f);
}

// b is a beast with two boxes: a head in front (breaks after 20 damage)
// and a body behind it.
std::vector<khy::HurtBox> headAndBody(khy::HitboxSet& set) {
    set.capsules.resize(2);
    set.capsules[0].name = "head";
    set.capsules[0].zone = khy::BodyZone::Head;
    set.capsules[0].breakHealth = 20.0f;
    set.capsules[1].name = "body";
    khy::applyZoneScales(set);
    std::vector<khy::HurtBox> boxes(2);
    boxes[0].shape = { { 0, 1.2f, -0.5f }, { 0, 1.4f, -0.5f }, 0.15f };
    boxes[1].shape = { { 0, 1.0f, -1.0f }, { 0, 1.0f, -1.6f }, 0.4f };
    for (int i = 0; i < 2; ++i) {
        boxes[static_cast<size_t>(i)].zone = set.capsules[static_cast<size_t>(i)].zone;
        boxes[static_cast<size_t>(i)].part = i;
        boxes[static_cast<size_t>(i)].damageScale = set.capsules[static_cast<size_t>(i)].damageScale;
        boxes[static_cast<size_t>(i)].poiseScale = set.capsules[static_cast<size_t>(i)].poiseScale;
    }
    return boxes;
}

// a's fist goes straight forward through the head (and the body behind it).
std::vector<khy::HitEvent> punchThrough(khy::CombatWorld& w, khy::CombatantId a, const khy::AttackDesc& atk) {
    khy::Combatant& c = w.get(a);
    c.clearStrikeVolumes(); // back at the start, not swept from the last punch's end
    c.setStrikeVolumes({ { { 0, 1.3f, 0.0f }, { 0, 1.3f, -0.05f }, 0.05f } });
    if (!c.attack(atk)) return {};
    for (int i = 0; i < 200 && c.state() != khy::Combatant::State::Active; ++i) w.step(kDt);
    c.setStrikeVolumes({ { { 0, 1.3f, -1.2f }, { 0, 1.3f, -1.25f }, 0.05f } });
    std::vector<khy::HitEvent> e = w.step(kDt);
    for (int i = 0; i < 200 && c.state() != khy::Combatant::State::Idle; ++i) w.step(kDt);
    return e;
}

TEST(Hitboxes, ZonesScaleTheHitAndAPartBreaksOnce) {
    khy::CombatantId a, b;
    khy::CombatWorld w = duelOf(a, b);
    khy::HitboxSet set;
    w.get(b).setHurtBoxes(headAndBody(set));
    w.get(b).setParts(set);
    w.get(b).stats().maxPoise = 1000.0f; // no knockdowns in the way
    w.get(b).reset();
    EXPECT_FLOAT_EQ(w.get(b).partHealth(0), 20.0f);
    EXPECT_FLOAT_EQ(w.get(b).partHealth(1), 0.0f); // the body doesn't break

    khy::AttackDesc jab = khy::AttackDesc::light();
    jab.damage = 10.0f;
    std::vector<khy::HitEvent> e = punchThrough(w, a, jab);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_EQ(e[0].zone, khy::BodyZone::Head); // touched first
    EXPECT_FLOAT_EQ(e[0].damage, 15.0f);        // x1.5 on the head
    EXPECT_FALSE(e[0].partBroken);
    EXPECT_FLOAT_EQ(w.get(b).partHealth(0), 5.0f);
    EXPECT_FLOAT_EQ(w.get(b).poise(), 1000.0f - jab.poiseDamage * 1.5f);

    e = punchThrough(w, a, jab);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_TRUE(e[0].partBroken);
    EXPECT_TRUE(w.get(b).partBroken(0));
    e = punchThrough(w, a, jab);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_FALSE(e[0].partBroken); // once

    // Cut off: the game turns the capsule off and the fist goes on to the body.
    set.capsules[0].off = true;
    {
        khy::HitboxSet onBones = set;
        for (khy::BoneCapsule& c : onBones.capsules) c.bone = 0;
        std::vector<khy::HurtBox> placed;
        khy::placeHitboxes(onBones, glm::mat4(1.0f), { glm::mat4(1.0f) }, placed);
        ASSERT_EQ(placed.size(), 1u);
        EXPECT_EQ(placed[0].part, 1); // the body keeps its number
        EXPECT_FLOAT_EQ(placed[0].damageScale, 1.0f);
    }
    std::vector<khy::HurtBox> boxes = headAndBody(set);
    boxes.erase(boxes.begin());
    w.get(b).setHurtBoxes(boxes);
    e = punchThrough(w, a, jab);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_EQ(e[0].zone, khy::BodyZone::Body);
    EXPECT_FLOAT_EQ(e[0].damage, 10.0f);

    // A new round: the head grows back.
    w.get(b).reset();
    EXPECT_FLOAT_EQ(w.get(b).partHealth(0), 20.0f);
}

TEST(Hitboxes, AnAttackOnlyLandsOnTheZonesItCanReach) {
    khy::CombatantId a, b;
    khy::CombatWorld w = duelOf(a, b);
    khy::HitboxSet set;
    w.get(b).setHurtBoxes(headAndBody(set));
    w.get(b).stats().maxPoise = 1000.0f;
    w.get(b).reset();
    // A body blow: passes the head, lands on the body behind it.
    khy::AttackDesc body = khy::AttackDesc::light();
    body.zones = khy::zoneBit(khy::BodyZone::Body);
    std::vector<khy::HitEvent> e = punchThrough(w, a, body);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_EQ(e[0].zone, khy::BodyZone::Body);
    // A leg sweep at the same height touches nothing.
    khy::AttackDesc low = khy::AttackDesc::light();
    low.zones = khy::zoneBit(khy::BodyZone::Leg);
    EXPECT_TRUE(punchThrough(w, a, low).empty());
}

TEST(Hitboxes, ZoneScalesComeFromTheZone) {
    khy::HitboxSet set;
    set.capsules.resize(3);
    set.capsules[0].zone = khy::BodyZone::Head;
    set.capsules[1].zone = khy::BodyZone::Arm;
    set.capsules[2].zone = khy::BodyZone::Weak;
    khy::ZoneScales sc;
    sc.damage[static_cast<int>(khy::BodyZone::Arm)] = 0.5f;
    khy::applyZoneScales(set, sc);
    EXPECT_FLOAT_EQ(set.capsules[0].damageScale, 1.5f);
    EXPECT_FLOAT_EQ(set.capsules[1].damageScale, 0.5f);
    EXPECT_FLOAT_EQ(set.capsules[2].damageScale, 2.0f);
    EXPECT_FLOAT_EQ(set.capsules[2].poiseScale, 1.5f);
    EXPECT_FLOAT_EQ(set.capsules[1].stunScale, 1.0f);
}

TEST(Hitboxes, AHitOnTheGuardArmStunsLess) {
    khy::CombatantId a, b;
    khy::CombatWorld w = duelOf(a, b);
    khy::HitboxSet set;
    std::vector<khy::HurtBox> boxes = headAndBody(set);
    boxes[0].zone = khy::BodyZone::Arm; // the front box is a raised forearm now
    boxes[0].damageScale = boxes[0].poiseScale = 0.35f;
    boxes[0].stunScale = 0.4f;
    w.get(b).setHurtBoxes(boxes);
    khy::AttackDesc jab = khy::AttackDesc::light();
    std::vector<khy::HitEvent> e = punchThrough(w, a, jab);
    ASSERT_EQ(e.size(), 1u);
    EXPECT_EQ(e[0].zone, khy::BodyZone::Arm);
    EXPECT_FLOAT_EQ(e[0].damage, jab.damage * 0.35f);
}

// A wall across the ring at z = -0.6, in front of b (at z = -1).
khy::CombatWorld::WallTouch wallAt(const khy::Capsule& from, const khy::Capsule& to) {
    khy::CombatWorld::WallTouch w;
    // The strike's tip (b end) crossing z = -0.6, straight-line.
    const float z0 = from.b.z, z1 = to.b.z;
    if (z0 > -0.6f && z1 <= -0.6f) {
        w.hit = true;
        w.when = (z0 + 0.6f) / (z0 - z1);
        w.point = glm::mix(from.b, to.b, w.when);
        w.normal = { 0, 0, 1 };
    }
    return w;
}

TEST(Hitboxes, ABladeBouncesOffAWallBeforeTheFoeBehindIt) {
    khy::CombatantId a, b;
    khy::CombatWorld w = duelOf(a, b);
    w.setWorldCheck(wallAt);
    khy::AttackDesc slash = khy::AttackDesc::heavy();
    slash.wallRecoil = true;
    slash.hitStop = 0.1f;
    khy::Combatant& c = w.get(a);
    c.setStrikeVolumes({ { { 0, 1.3f, 0.0f }, { 0, 1.3f, -0.1f }, 0.05f } });
    ASSERT_TRUE(c.attack(slash));
    for (int i = 0; i < 200 && c.state() != khy::Combatant::State::Active; ++i) w.step(kDt);
    // One step thrusts it through the wall and into b.
    c.setStrikeVolumes({ { { 0, 1.3f, -0.6f }, { 0, 1.3f, -1.1f }, 0.05f } });
    EXPECT_TRUE(w.step(kDt).empty()); // b isn't hit
    ASSERT_EQ(w.recoilsLastStep().size(), 1u);
    EXPECT_EQ(w.recoilsLastStep()[0].attacker, a);
    EXPECT_NEAR(w.recoilsLastStep()[0].point.z, -0.6f, 1e-4f);
    EXPECT_EQ(c.state(), khy::Combatant::State::Stunned);
    EXPECT_TRUE(c.held());
    EXPECT_FLOAT_EQ(w.get(b).health(), 100.0f);
    // The swing is over: later steps don't hit through.
    for (int i = 0; i < 5; ++i) EXPECT_TRUE(w.step(kDt).empty());

    // Without wallRecoil (a fist) the same thrust lands.
    for (int i = 0; i < 200 && c.state() != khy::Combatant::State::Idle; ++i) w.step(kDt);
    slash.wallRecoil = false;
    c.clearStrikeVolumes();
    c.setStrikeVolumes({ { { 0, 1.3f, 0.0f }, { 0, 1.3f, -0.1f }, 0.05f } });
    ASSERT_TRUE(c.attack(slash));
    for (int i = 0; i < 200 && c.state() != khy::Combatant::State::Active; ++i) w.step(kDt);
    c.setStrikeVolumes({ { { 0, 1.3f, -0.6f }, { 0, 1.3f, -1.1f }, 0.05f } });
    EXPECT_EQ(w.step(kDt).size(), 1u);
    EXPECT_TRUE(w.recoilsLastStep().empty());
}

TEST(Hitboxes, LayeredCullingKeepsEveryHitOfAHordeAndSkipsMostTests) {
    // 600 goblins in a 40 m square, each 16 small capsules; 60 of them
    // swing a blade. Every swing's hits must match testing every box of
    // every fighter by brute force.
    khy::CombatWorld w;
    uint32_t seed = 12345;
    auto rnd = [&]() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>(seed >> 8) / 16777216.0f;
    };
    struct Body { khy::CombatantId id; glm::vec3 feet; std::vector<khy::HurtBox> boxes; };
    std::vector<Body> bodies;
    for (int i = 0; i < 600; ++i) {
        Body b;
        // Tough goblins: a second blade still finds one a first one hit
        // (not knocked down or dead).
        khy::CombatStats tough = khy::CombatStats::grunt();
        tough.maxHealth = tough.maxPoise = 1e6f;
        b.id = w.add(i < 60 ? 0 : 1, tough);
        b.feet = { rnd() * 40.0f - 20.0f, 0.0f, rnd() * 40.0f - 20.0f };
        w.get(b.id).place(b.feet, { rnd() - 0.5f, 0.0f, rnd() - 0.5f + 1e-3f });
        for (int k = 0; k < 16; ++k) {
            khy::HurtBox h;
            const glm::vec3 c = b.feet + glm::vec3(rnd() * 0.8f - 0.4f, 0.2f + rnd() * 1.4f, rnd() * 0.8f - 0.4f);
            h.shape = { c, c + glm::vec3(rnd() * 0.4f - 0.2f, rnd() * 0.3f, rnd() * 0.4f - 0.2f), 0.04f + rnd() * 0.08f };
            h.part = k;
            b.boxes.push_back(h);
        }
        // One goblin has a 2.5 m tail: further out than the old 1.2 m search.
        if (i == 300) {
            khy::HurtBox tail;
            tail.shape = { b.feet + glm::vec3(0, 0.5f, 0), b.feet + glm::vec3(2.5f, 0.5f, 0), 0.1f };
            tail.zone = khy::BodyZone::Tail;
            tail.part = 16;
            b.boxes.push_back(tail);
        }
        w.get(b.id).setHurtBoxes(b.boxes);
        bodies.push_back(std::move(b));
    }
    khy::AttackDesc sweep = khy::AttackDesc::light();
    sweep.sweep = true; // hits everyone it touches: every hit counts
    std::vector<std::pair<khy::Capsule, khy::Capsule>> blades(60);
    for (int i = 0; i < 60; ++i) {
        khy::Combatant& c = w.get(bodies[static_cast<size_t>(i)].id);
        const glm::vec3 f = bodies[static_cast<size_t>(i)].feet + glm::vec3(0, 1.1f, 0);
        const float a0 = rnd() * 6.283f, a1 = a0 + 1.5f;
        // A 1.3 m blade from the hand, swung through 86 degrees in a step.
        const glm::vec3 d0(std::cos(a0), 0, std::sin(a0)), d1(std::cos(a1), 0, std::sin(a1));
        blades[static_cast<size_t>(i)] = { { f + d0 * 0.3f, f + d0 * 1.6f, 0.03f }, { f + d1 * 0.3f, f + d1 * 1.6f, 0.03f } };
        if (i == 0) {
            // Aimed at the long tail, from 2 m past the goblin it belongs to.
            const glm::vec3 t = bodies[300].feet + glm::vec3(2.2f, 0.5f, 0);
            blades[0] = { { t + glm::vec3(0, 0.6f, -0.5f), t + glm::vec3(0, 0.6f, 0.5f), 0.03f }, { t + glm::vec3(0, -0.6f, -0.5f), t + glm::vec3(0, -0.6f, 0.5f), 0.03f } };
        }
        c.setStrikeVolumes({ blades[static_cast<size_t>(i)].first });
        ASSERT_TRUE(c.attack(sweep));
    }
    // Wind up without moving the blades (and with no one swinging yet).
    // Until one step is left: the next one goes active and sweeps.
    for (int i = 0; i < 200 && w.get(bodies[0].id).windupLeft() > kDt * 1.5f; ++i) {
        for (int k = 0; k < 60; ++k) w.get(bodies[static_cast<size_t>(k)].id).setStrikeVolumes({ blades[static_cast<size_t>(k)].first });
        ASSERT_TRUE(w.step(kDt).empty());
    }
    for (int k = 0; k < 60; ++k) w.get(bodies[static_cast<size_t>(k)].id).setStrikeVolumes({ blades[static_cast<size_t>(k)].first });
    for (int k = 0; k < 60; ++k) w.get(bodies[static_cast<size_t>(k)].id).setStrikeVolumes({ blades[static_cast<size_t>(k)].second });
    const auto t0 = std::chrono::steady_clock::now();
    const std::vector<khy::HitEvent> hits = w.step(kDt);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

    // The brute force: every blade against every box of every other-team body.
    std::vector<std::pair<khy::CombatantId, khy::CombatantId>> want, got;
    size_t bruteTests = 0;
    for (int i = 0; i < 60; ++i)
        for (size_t t = 60; t < bodies.size(); ++t) {
            bool hit = false;
            for (const khy::HurtBox& h : bodies[t].boxes) {
                bruteTests += static_cast<size_t>(khy::sweepSteps(blades[static_cast<size_t>(i)].first, blades[static_cast<size_t>(i)].second, h.shape.radius));
                hit = hit || khy::sweepCapsule(blades[static_cast<size_t>(i)].first, blades[static_cast<size_t>(i)].second, h.shape).hit;
            }
            if (hit) want.emplace_back(bodies[static_cast<size_t>(i)].id, bodies[t].id);
        }
    for (const khy::HitEvent& e : hits) got.emplace_back(e.attacker, e.target);
    std::sort(want.begin(), want.end());
    std::sort(got.begin(), got.end());
    EXPECT_EQ(got, want);
    EXPECT_GT(want.size(), 5u);
    EXPECT_TRUE(std::find(want.begin(), want.end(), std::make_pair(bodies[0].id, bodies[300].id)) != want.end()); // the tail
    // The layers do a small part of the brute force's capsule tests.
    EXPECT_LT(w.capsuleTestsLastStep() * 20, bruteTests);
    EXPECT_GT(w.boxesCulledLastStep(), 0u);
    std::printf("horde: %.3f ms, %zu hits; %zu capsule tests (brute force %zu), %zu fighters and %zu boxes culled by bounds\n", ms, hits.size(),
                w.capsuleTestsLastStep(), bruteTests, w.fightersCulledLastStep(), w.boxesCulledLastStep());
}

} // namespace
