// Ragdolls on Jolt (RigidWorld::addRagdoll, issue #31): limits, limb
// self-collision, settling, cleanup.
#include "khy/Parse.h"
#include "khy/PoweredRagdoll.h"
#include "khy/ProceduralAnim.h"
#include "khy/Ragdoll.h"
#include "khy/RigidWorld.h"
#include "RagdollTestRigs.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cmath>

namespace {

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

void ground(khy::RigidWorld& w) {
    khy::RigidWorld::BodyDesc g;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    if (const char* f = std::getenv("KHY_GROUND_FRICTION")) g.friction = khy::toFloat(f);
    ASSERT_NE(w.add(g), khy::RigidWorld::kNoBody);
}

// A standing humanoid (arms down), Synty bone names, feet at y = 0.
khy::ModelData standing() {
    khy::ModelData m;
    auto add = [&](const char* name, int parent, glm::vec3 offset) {
        khy::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), offset);
        m.bones.push_back(b);
        return static_cast<int>(m.bones.size()) - 1;
    };
    int root = add("Root", -1, { 0, 0, 0 });
    int pelvis = add("Pelvis", root, { 0, 0.97f, 0 });
    int s1 = add("spine_01", pelvis, { 0, 0.1f, 0 });
    int s2 = add("spine_02", s1, { 0, 0.15f, 0 });
    int s3 = add("spine_03", s2, { 0, 0.15f, 0 });
    int neck = add("neck_01", s3, { 0, 0.15f, 0 });
    add("head", neck, { 0, 0.1f, 0 });
    for (int side : { 1, -1 }) {
        const bool left = side > 0;
        int ua = add(left ? "UpperArm_L" : "UpperArm_R", s3, { static_cast<float>(side) * 0.2f, 0.05f, 0 });
        int la = add(left ? "lowerarm_l" : "lowerarm_r", ua, { static_cast<float>(side) * 0.05f, -0.28f, 0 });
        add(left ? "Hand_L" : "Hand_R", la, { 0, -0.25f, 0.02f });
        int th = add(left ? "Thigh_L" : "Thigh_R", pelvis, { static_cast<float>(side) * 0.1f, -0.05f, 0 });
        int ca = add(left ? "calf_l" : "calf_r", th, { 0, -0.45f, 0 });
        add(left ? "Foot_L" : "Foot_R", ca, { 0, -0.42f, 0 });
    }
    return m;
}

khy::RagdollDesc humanoid(const glm::vec3& at = glm::vec3(0.0f)) {
    khy::ModelData m = standing();
    auto world = khy::computeRestPose(m);
    for (auto& w : world) w = glm::translate(glm::mat4(1.0f), at) * w;
    return khy::buildHumanoidRagdoll(m, world);
}

int jointTo(const khy::RagdollDesc& d, const char* body) {
    for (size_t i = 0; i < d.joints.size(); ++i)
        if (d.joints[i].bodyB == d.findBody(body)) return static_cast<int>(i);
    return -1;
}

// World position of a joint's anchor as seen from body `b`.
glm::vec3 anchorOn(const khy::RagdollDesc& d, const std::vector<glm::mat4>& now, int joint, int b) {
    const glm::mat4& t0 = d.bodies[static_cast<size_t>(b)].transform;
    const glm::vec3 local = glm::transpose(glm::mat3(t0)) * (d.joints[static_cast<size_t>(joint)].anchor - glm::vec3(t0[3]));
    return glm::vec3(now[static_cast<size_t>(b)] * glm::vec4(local, 1.0f));
}

} // namespace

TEST(JoltRagdoll, FallsSettlesAndStaysInOnePiece) {
    khy::RigidWorld w(single());
    ground(w);
    const khy::RagdollDesc d = humanoid(glm::vec3(0, 0.05f, 0));
    ASSERT_EQ(d.bodies.size(), 11u);
    const size_t before = w.bodyCount();
    auto id = w.addRagdoll(d, glm::vec3(0.0f));
    ASSERT_NE(id, 0u);
    EXPECT_EQ(w.bodyCount(), before + 11);
    EXPECT_EQ(w.ragdollCount(), 1u);
    // Shove the torso so it topples.
    const auto bodies = w.ragdollBodies(id);
    w.addImpulse(bodies[static_cast<size_t>(d.findBody("torso"))], glm::vec3(0, 0, 60.0f), glm::vec3(d.bodies[static_cast<size_t>(d.findBody("torso"))].transform[3]));
    for (int i = 0; i < 300; ++i) w.step(1.0f / 60.0f);
    std::vector<glm::mat4> now;
    ASSERT_TRUE(w.ragdollTransforms(id, now));
    for (size_t b = 0; b < now.size(); ++b) {
        EXPECT_GT(now[b][3].y, 0.0f) << d.bodies[b].name; // on the ground, not in it
        EXPECT_LT(now[b][3].y, 0.8f) << d.bodies[b].name; // fell over (maybe onto its knees)
        EXPECT_LT(glm::length(w.velocity(bodies[b])), 0.2f) << d.bodies[b].name;
    }
    EXPECT_LT(now[static_cast<size_t>(d.findBody("head"))][3].y, 0.5f);
    // Joints held: both bodies still agree where each anchor is.
    for (size_t j = 0; j < d.joints.size(); ++j) {
        const glm::vec3 a = anchorOn(d, now, static_cast<int>(j), d.joints[j].bodyA);
        const glm::vec3 b = anchorOn(d, now, static_cast<int>(j), d.joints[j].bodyB);
        EXPECT_LT(glm::distance(a, b), 0.03f) << "joint " << j;
    }
    w.removeRagdoll(id);
    EXPECT_EQ(w.bodyCount(), before);
    EXPECT_EQ(w.ragdollCount(), 0u);
    EXPECT_FALSE(w.ragdollTransforms(id, now));
    w.removeRagdoll(id); // twice is fine
}

TEST(JoltRagdoll, KneesBendOneWayOnly) {
    khy::RigidWorld w(single());
    const khy::RagdollDesc d = humanoid(glm::vec3(0, 5, 0));
    auto id = w.addRagdoll(d, glm::vec3(0.0f));
    ASSERT_NE(id, 0u);
    const int knee = jointTo(d, "calf_l");
    ASSERT_GE(knee, 0);
    ASSERT_TRUE(d.joints[static_cast<size_t>(knee)].hinge);
    const auto bodies = w.ragdollBodies(id);
    const khy::RigidWorld::BodyId calf = bodies[static_cast<size_t>(d.findBody("calf_l"))];
    // Kick the foot forward, hard, every step (+Z is in front: that would
    // hyperextend). A kick can overshoot the stop for a step; it doesn't give.
    for (int i = 0; i < 30; ++i) {
        w.addImpulse(calf, glm::vec3(0, 0, 3.0f), w.position(calf) + glm::vec3(0, -0.2f, 0));
        w.step(1.0f / 60.0f);
        EXPECT_GT(w.ragdollHingeAngle(id, knee), -12.0f) << "step " << i;
    }
    EXPECT_GT(w.ragdollHingeAngle(id, knee), -6.0f);
    w.removeRagdoll(id);
    // Backward: it bends, up to the limit.
    id = w.addRagdoll(d, glm::vec3(0.0f));
    const khy::RigidWorld::BodyId calf2 = w.ragdollBodies(id)[static_cast<size_t>(d.findBody("calf_l"))];
    float most = 0.0f;
    for (int i = 0; i < 60; ++i) {
        w.addImpulse(calf2, glm::vec3(0, 0, -4.0f), w.position(calf2) + glm::vec3(0, -0.2f, 0));
        w.step(1.0f / 60.0f);
        most = std::max(most, w.ragdollHingeAngle(id, knee));
    }
    EXPECT_GT(most, 45.0f);
    EXPECT_LT(most, 155.0f);
}

TEST(JoltRagdoll, LimbsCollideWithEachOtherButNotAcrossAJoint) {
    khy::RigidWorld w(single());
    ground(w);
    // Two loose boxes of one ragdoll, one above the other: they stack.
    khy::RagdollDesc d;
    khy::RagdollBody low, high;
    low.name = "low";
    low.transform = glm::translate(glm::mat4(1.0f), glm::vec3(0, 0.1f, 0));
    low.halfExtents = glm::vec3(0.3f, 0.1f, 0.3f);
    high = low;
    high.name = "high";
    high.transform = glm::translate(glm::mat4(1.0f), glm::vec3(0, 1.0f, 0));
    d.bodies = { low, high };
    auto id = w.addRagdoll(d, glm::vec3(0.0f));
    ASSERT_NE(id, 0u);
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    std::vector<glm::mat4> now;
    ASSERT_TRUE(w.ragdollTransforms(id, now));
    EXPECT_NEAR(now[1][3].y, 0.3f, 0.05f); // resting on the other one
    w.removeRagdoll(id);

    // Overlapping and joined (an arm against the torso): no explosion.
    high.transform = glm::translate(glm::mat4(1.0f), glm::vec3(0.05f, 0.15f, 0));
    d.bodies = { low, high };
    khy::RagdollJoint j;
    j.bodyA = 0;
    j.bodyB = 1;
    j.anchor = glm::vec3(0.0f, 0.12f, 0.0f);
    d.joints = { j };
    id = w.addRagdoll(d, glm::vec3(0.0f));
    ASSERT_NE(id, 0u);
    float fastest = 0.0f;
    for (int i = 0; i < 60; ++i) {
        w.step(1.0f / 60.0f);
        for (auto b : w.ragdollBodies(id)) fastest = std::max(fastest, glm::length(w.velocity(b)));
    }
    EXPECT_LT(fastest, 1.0f);
}

TEST(JoltRagdoll, BadDescriptionsAreRefused) {
    khy::RigidWorld w(single());
    EXPECT_EQ(w.addRagdoll(khy::RagdollDesc{}, glm::vec3(0.0f)), 0u);
    khy::RagdollDesc d;
    d.bodies.resize(1);
    khy::RagdollJoint j;
    j.bodyA = 0;
    j.bodyB = 3; // no such body
    d.joints = { j };
    const size_t before = w.bodyCount();
    EXPECT_EQ(w.addRagdoll(d, glm::vec3(0.0f)), 0u);
    EXPECT_EQ(w.bodyCount(), before);
    EXPECT_FLOAT_EQ(w.ragdollHingeAngle(99, 0), 0.0f);
    EXPECT_TRUE(w.ragdollBodies(99).empty());
}

TEST(JoltRagdoll, ThrownRagdollKeepsItsVelocity) {
    khy::RigidWorld w(single());
    const khy::RagdollDesc d = humanoid(glm::vec3(0, 10, 0));
    auto id = w.addRagdoll(d, glm::vec3(3.0f, 0.0f, 0.0f));
    ASSERT_NE(id, 0u);
    w.step(1.0f / 60.0f);
    for (khy::RigidWorld::BodyId b : w.ragdollBodies(id)) EXPECT_NEAR(w.velocity(b).x, 3.0f, 0.3f);
}

namespace {

// Forward/back angle of the left thigh in the pelvis's frame (0 = straight
// down as built, positive = forward).
float thighSwing(const khy::RagdollDesc& d, const std::vector<glm::mat4>& now) {
    const int pelvis = d.findBody("pelvis"), thigh = d.findBody("thigh_l");
    const glm::mat3 p0(d.bodies[static_cast<size_t>(pelvis)].transform), p(now[static_cast<size_t>(pelvis)]);
    const glm::vec3 local = glm::transpose(p) * glm::normalize(glm::vec3(now[static_cast<size_t>(thigh)][1]));
    const glm::vec3 down = glm::transpose(p0) * glm::vec3(0, -1, 0), fwd = glm::transpose(p0) * glm::vec3(0, 0, 1);
    return glm::degrees(std::atan2(glm::dot(local, fwd), glm::dot(local, down)));
}

float kickThigh(const khy::RagdollDesc& d, float impulse, bool limited = true) {
    khy::RigidWorld w(single());
    khy::RagdollDesc desc = d;
    if (!limited) desc.findJoint("hip_l")->limited = false;
    auto id = w.addRagdoll(desc, glm::vec3(0.0f));
    EXPECT_NE(id, 0u);
    // Hold the pelvis still, so only the hip moves.
    w.setMotion(w.ragdollBodies(id)[static_cast<size_t>(desc.findBody("pelvis"))], khy::RigidWorld::Motion::Kinematic);
    const khy::RigidWorld::BodyId thigh = w.ragdollBodies(id)[static_cast<size_t>(desc.findBody("thigh_l"))];
    float most = 0.0f;
    std::vector<glm::mat4> now;
    for (int i = 0; i < 60; ++i) {
        w.addImpulse(thigh, glm::vec3(0, 0, impulse), w.position(thigh) + glm::vec3(0, -0.2f, 0));
        w.step(1.0f / 60.0f);
        w.ragdollTransforms(id, now);
        const float a = thighSwing(desc, now);
        most = impulse > 0.0f ? std::max(most, a) : std::min(most, a);
    }
    return most;
}

} // namespace

// A hip flexes ~120 degrees forward but extends only ~20 back.
TEST(JoltRagdoll, HipsSwingFarForwardButLittleBack) {
    const khy::RagdollDesc d = humanoid(glm::vec3(0, 5, 0));
    const float forward = kickThigh(d, 3.0f);
    const float back = kickThigh(d, -3.0f);
    EXPECT_GT(forward, 100.0f);
    EXPECT_LT(forward, 135.0f);
    EXPECT_LT(back, -10.0f); // it does move back
    EXPECT_GT(back, -30.0f); // but not far
    // An override with no limits swings well past that.
    EXPECT_LT(kickThigh(d, -3.0f, false), -60.0f);
}

TEST(JoltRagdoll, QuadrupedFallsSettlesAndItsKneesStayInRange) {
    khy::RigidWorld w(single());
    ground(w);
    khy::ModelData m = khy_test::quadrupedSkeleton();
    auto world = khy::computeRestPose(m);
    // Horse.fbx is ~6 units tall: scale to a 1.7 m horse, 1 m up.
    const glm::mat4 place = glm::translate(glm::mat4(1.0f), glm::vec3(0, 1.0f, 0)) * glm::scale(glm::mat4(1.0f), glm::vec3(0.28f));
    for (auto& b : world) b = place * b;
    const khy::RagdollDesc d = khy::buildQuadrupedRagdoll(m, world, 500.0f);
    ASSERT_EQ(d.bodies.size(), 13u);
    auto id = w.addRagdoll(d, glm::vec3(0.0f));
    ASSERT_NE(id, 0u);
    const auto bodies = w.ragdollBodies(id);
    // Knock it over sideways.
    w.addImpulse(bodies[static_cast<size_t>(d.findBody("chest"))], glm::vec3(700.0f, 0, 0), glm::vec3(d.bodies[static_cast<size_t>(d.findBody("chest"))].transform[3]) + glm::vec3(0, 0.3f, 0));
    for (int i = 0; i < 360; ++i) {
        w.step(1.0f / 60.0f);
        for (size_t j = 0; j < d.joints.size(); ++j) {
            if (!d.joints[j].hinge) continue;
            const float a = w.ragdollHingeAngle(id, static_cast<int>(j));
            EXPECT_GT(a, d.joints[j].hingeMinDegrees - 8.0f) << d.joints[j].name << " step " << i;
            EXPECT_LT(a, d.joints[j].hingeMaxDegrees + 8.0f) << d.joints[j].name << " step " << i;
        }
    }
    std::vector<glm::mat4> now;
    ASSERT_TRUE(w.ragdollTransforms(id, now));
    for (size_t b = 0; b < now.size(); ++b) {
        EXPECT_GT(now[b][3].y, 0.0f) << d.bodies[b].name;
        EXPECT_LT(glm::length(w.velocity(bodies[b])), 0.3f) << d.bodies[b].name;
    }
    for (size_t j = 0; j < d.joints.size(); ++j) {
        const glm::vec3 a = anchorOn(d, now, static_cast<int>(j), d.joints[j].bodyA);
        const glm::vec3 b = anchorOn(d, now, static_cast<int>(j), d.joints[j].bodyB);
        EXPECT_LT(glm::distance(a, b), 0.05f) << d.joints[j].name;
    }
}

TEST(RigidWorld, MassOverridesDensity) {
    khy::RigidWorld w(single());
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.5f);
    d.mass = 2.0f; // a 1 m cube of water would be 1000 kg
    auto b = w.add(d);
    ASSERT_NE(b, khy::RigidWorld::kNoBody);
    w.addImpulse(b, glm::vec3(4.0f, 0, 0), w.position(b));
    EXPECT_NEAR(w.velocity(b).x, 2.0f, 1e-3f);
}

// Active ragdolls (khy/ProceduralAnim.h): joint motors toward a pose.
TEST(JoltRagdoll, MotorsHoldAJointAtItsTarget) {
    khy::RigidWorld w(single());
    const khy::RagdollDesc d = humanoid(glm::vec3(0, 20, 0)); // falling freely: only the motors bend it
    auto id = w.addRagdoll(d, glm::vec3(0.0f));
    ASSERT_NE(id, 0u);
    const int knee = jointTo(d, "calf_l");
    ASSERT_GE(knee, 0);
    const khy::RagdollJoint& j = d.joints[static_cast<size_t>(knee)];
    khy::RagdollDrive drive;
    for (const auto& b : d.bodies) drive.targets.push_back(b.transform);
    drive.jointStrength.assign(d.joints.size(), 1.0f);
    // The calf bent 60 degrees about the knee.
    const glm::mat4 bend = glm::translate(glm::mat4(1.0f), j.anchor) * glm::mat4_cast(glm::angleAxis(glm::radians(60.0f), glm::normalize(j.hingeAxis))) *
                           glm::translate(glm::mat4(1.0f), -j.anchor);
    drive.targets[static_cast<size_t>(j.bodyB)] = bend * drive.targets[static_cast<size_t>(j.bodyB)];
    for (int i = 0; i < 90; ++i) {
        ASSERT_TRUE(w.driveRagdoll(id, drive));
        w.step(1.0f / 60.0f);
    }
    EXPECT_NEAR(w.ragdollHingeAngle(id, knee), 60.0f, 8.0f);
    // Strength 0: the motor lets go (and a mismatched drive is refused).
    drive.jointStrength.assign(d.joints.size(), 0.0f);
    EXPECT_TRUE(w.driveRagdoll(id, drive));
    drive.jointStrength.pop_back();
    EXPECT_FALSE(w.driveRagdoll(id, drive));
    EXPECT_FALSE(w.driveRagdoll(12345, drive));
}

TEST(JoltRagdoll, ActiveRagdollStaysStandingAndLimpOneFalls) {
    for (bool active : { true, false }) {
        khy::RigidWorld w(single());
        ground(w);
        const khy::RagdollDesc d = humanoid(glm::vec3(0, 0.02f, 0));
        auto id = w.addRagdoll(d, glm::vec3(0.0f));
        ASSERT_NE(id, 0u);
        khy::ActiveRagdoll a(d);
        std::vector<glm::mat4> start;
        start.reserve(d.bodies.size());
        for (const auto& b : d.bodies) start.push_back(b.transform);
        a.setTargets(start);
        // A light shove, so it goes Active and has something to recover from.
        const int torso = d.findBody("torso");
        a.hit(torso, glm::vec3(0, 0, 1.0f));
        w.addVelocity(w.ragdollBodies(id)[static_cast<size_t>(torso)], glm::vec3(0, 0, 1.0f));
        std::vector<glm::mat4> now;
        for (int i = 0; i < 180; ++i) {
            ASSERT_TRUE(w.ragdollTransforms(id, now));
            a.update(1.0f / 60.0f, now);
            if (active && a.physical()) w.driveRagdoll(id, a.drive());
            w.step(1.0f / 60.0f);
        }
        ASSERT_TRUE(w.ragdollTransforms(id, now));
        const float head = now[static_cast<size_t>(d.findBody("head"))][3].y;
        if (active) {
            EXPECT_GT(head, 1.4f) << "the active ragdoll should still be standing";
            EXPECT_EQ(a.state(), khy::ActiveRagdoll::State::Animated); // recovered and handed back
        } else {
            EXPECT_LT(head, 0.8f) << "without motors it should have fallen";
        }
    }
}

TEST(JoltRagdoll, BallJointMotorsReachTheirTarget) {
    khy::RigidWorld w(single());
    const khy::RagdollDesc d = humanoid(glm::vec3(0, 20, 0)); // free fall: only the motors act
    auto id = w.addRagdoll(d, glm::vec3(0.0f));
    ASSERT_NE(id, 0u);
    const int torso = d.findBody("torso"), pelvis = d.findBody("pelvis");
    int spine = -1;
    for (size_t j = 0; j < d.joints.size(); ++j)
        if (d.joints[j].bodyA == pelvis && d.joints[j].bodyB == torso) spine = static_cast<int>(j);
    ASSERT_GE(spine, 0);
    khy::RagdollDrive drive;
    for (const auto& b : d.bodies) drive.targets.push_back(b.transform);
    drive.jointStrength.assign(d.joints.size(), 1.0f);
    // Everything above the pelvis leans 30 degrees forward about the spine joint.
    const glm::vec3 anchor = d.joints[static_cast<size_t>(spine)].anchor;
    const glm::mat4 lean = glm::translate(glm::mat4(1.0f), anchor) * glm::mat4_cast(glm::angleAxis(glm::radians(30.0f), glm::vec3(1, 0, 0))) *
                           glm::translate(glm::mat4(1.0f), -anchor);
    for (size_t b = 0; b < d.bodies.size(); ++b)
        if (d.bodies[b].transform[3].y > anchor.y + 0.01f) drive.targets[b] = lean * drive.targets[b];
    for (int i = 0; i < 120; ++i) {
        ASSERT_TRUE(w.driveRagdoll(id, drive));
        w.step(1.0f / 60.0f);
    }
    std::vector<glm::mat4> now;
    ASSERT_TRUE(w.ragdollTransforms(id, now));
    // The torso's orientation relative to the pelvis, compared with the target's.
    auto rot = [](const glm::mat4& m) { return glm::quat_cast(glm::mat3(m)); };
    const glm::quat got = glm::inverse(rot(now[static_cast<size_t>(pelvis)])) * rot(now[static_cast<size_t>(torso)]);
    const glm::quat want = glm::inverse(rot(drive.targets[static_cast<size_t>(pelvis)])) * rot(drive.targets[static_cast<size_t>(torso)]);
    EXPECT_LT(glm::degrees(glm::angle(glm::normalize(glm::inverse(want) * got))), 6.0f);
}

// Task 196b (the 196 PC run): after a light hit on the chest the partner leaned back about 40
// degrees, stiff, for seconds, feet planted, so the next swings passed over it. On Jolt now: a
// flinch gives and is back with the clip within about half a second, a stagger steps and is back
// within its time, standing, and neither falls; a big blow falls and says so.
namespace {
struct ChestHit {
    float maxTilt = 0.0f, tiltAtHalf = -1.0f, physicalFor = 0.0f, headAtEnd = 0.0f;
    int falls = 0;
    khy::HitReaction reaction = khy::HitReaction::None;
};
ChestHit hitTheChest(float push) {
    ChestHit out;
    khy::RigidWorld w(single());
    ground(w);
    const khy::RagdollDesc d = humanoid(glm::vec3(0, 0.02f, 0));
    auto id = w.addRagdoll(d, glm::vec3(0.0f));
    if (!id) return out;
    khy::PoweredRagdoll r(d);
    r.setRoot(glm::vec3(0.0f), glm::vec3(0, 0, 1));
    r.plantFeet(glm::vec3(0.1f, 0.05f, 0.0f), glm::vec3(-0.1f, 0.05f, 0.0f));
    std::vector<glm::mat4> clip;
    clip.reserve(d.bodies.size());
    for (const auto& b : d.bodies) clip.push_back(b.transform);
    const int torso = d.findBody("torso");
    // The attacker in front (+z), the blow pushing back.
    out.reaction = r.hit(torso, glm::vec3(0, 0, -push), 0.0f, false, glm::vec3(0, 0, 1.5f));
    const auto bodies = w.ragdollBodies(id);
    for (size_t i = 0; i < r.pushes().size(); ++i)
        if (glm::length(r.pushes()[i]) > 1e-4f) w.addVelocity(bodies[i], r.pushes()[i]);
    std::vector<glm::mat4> now;
    float t = 0.0f;
    for (int f = 0; f < 240; ++f) {
        if (!w.ragdollTransforms(id, now)) break;
        if (r.physical()) {
            // The clip's targets at the ragdoll's root (it may have stepped back).
            std::vector<glm::mat4> targets = clip;
            for (auto& m : targets) m[3] += glm::vec4(r.root(), 0.0f);
            r.update(1.0f / 60.0f, now, targets);
            if (r.physical()) {
                w.driveRagdoll(id, r.drive());
                out.physicalFor = t;
            }
        }
        out.maxTilt = std::max(out.maxTilt, r.tilt());
        if (out.tiltAtHalf < 0.0f && t >= 0.5f) out.tiltAtHalf = r.state() == khy::PoweredRagdoll::State::Reacting ? r.tilt() : 0.0f;
        w.step(1.0f / 60.0f);
        t += 1.0f / 60.0f;
    }
    if (w.ragdollTransforms(id, now)) out.headAtEnd = now[static_cast<size_t>(d.findBody("head"))][3].y;
    out.falls = r.falls();
    return out;
}
} // namespace

TEST(JoltRagdoll, AChestFlinchGivesAndIsBackWithinHalfASecond) {
    const ChestHit h = hitTheChest(1.2f);
    EXPECT_EQ(h.reaction, khy::HitReaction::Flinch);
    EXPECT_EQ(h.falls, 0);
    EXPECT_LT(h.physicalFor, 0.5f + 0.26f + 0.25f + 0.05f) << "a flinch held the body for " << h.physicalFor << " s";
    EXPECT_LT(h.tiltAtHalf, 18.0f);
    EXPECT_GT(h.headAtEnd, 1.4f) << "it should stand";
}

TEST(JoltRagdoll, AChestStaggerStepsAndIsBackStanding) {
    const ChestHit h = hitTheChest(3.0f);
    EXPECT_EQ(h.reaction, khy::HitReaction::Stagger);
    EXPECT_EQ(h.falls, 0);
    EXPECT_LT(h.physicalFor, 1.1f + 0.26f + 0.25f + 0.05f);
    // (Before 196b it leaned on to 50 degrees and fell, with no word in the log.)
    EXPECT_LT(h.maxTilt, 40.0f);
    EXPECT_LT(h.tiltAtHalf, 20.0f);
    EXPECT_GT(h.headAtEnd, 1.4f);
}

TEST(JoltRagdoll, ABigBlowFallsAndSaysWhy) {
    const ChestHit h = hitTheChest(6.0f);
    EXPECT_EQ(h.reaction, khy::HitReaction::Fall);
    EXPECT_GE(h.falls, 1);
}

// The get-up (2026-11-25, CB: "the ragdoll get-up floats for a moment"): down by a big blow, lying, up again.
// KHY_RISE_REPORT=1 prints every 5th frame of the rise: the pelvis, the lowest foot and hand, the chest.
namespace {
void riseFrom(bool faceDownWanted, float slab = 0.0f, bool pushOff = false) {
    khy::RigidWorld w(single());
    ground(w);
    if (slab > 0.0f) { // a raised floor ahead (z 1.45 to 3): the hands of a face-down get-up land on it
        khy::RigidWorld::BodyDesc g;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(50.0f, 0.5f * slab, 0.775f);
        g.position = glm::vec3(0.0f, 0.5f * slab, 2.225f);
        ASSERT_NE(w.add(g), khy::RigidWorld::kNoBody);
    }
    const khy::RagdollDesc d = humanoid(glm::vec3(0, 0.02f, 0));
    auto id = w.addRagdoll(d, glm::vec3(0.0f));
    ASSERT_TRUE(id);
    khy::PoweredRagdoll r(d, [&] {
        khy::PoweredRagdollSettings st;
        st.pushOffGetUp = pushOff;
        if (pushOff) st.riseSeconds = 1.0f;
        return st;
    }());
    r.setRoot(glm::vec3(0.0f), glm::vec3(0, 0, 1));
    if (slab > 0.0f) r.setFloorQuery([slab](const glm::vec3& p) { return p.z > 1.45f && p.z < 3.0f ? slab : 0.0f; });
    r.plantFeet(glm::vec3(0.1f, 0.05f, 0.0f), glm::vec3(-0.1f, 0.05f, 0.0f));
    std::vector<glm::mat4> clip;
    clip.reserve(d.bodies.size());
    for (const auto& b : d.bodies) clip.push_back(b.transform);
    // Face up: knocked back (the attacker in front, +z); face down: knocked forward (the attacker behind).
    r.hit(d.findBody("torso"), glm::vec3(0, 0, faceDownWanted ? 6.0f : -6.0f), 0.0f, false, glm::vec3(0, 0, faceDownWanted ? -1.5f : 1.5f));
    const auto bodies = w.ragdollBodies(id);
    for (size_t i = 0; i < r.pushes().size(); ++i)
        if (glm::length(r.pushes()[i]) > 1e-4f) w.addVelocity(bodies[i], r.pushes()[i]);
    if (std::getenv("KHY_RISE_REPORT")) {
        std::printf("bodies:");
        for (const auto& b : d.bodies) std::printf(" %s", b.name.c_str());
        std::printf("\n");
    }
    std::vector<glm::mat4> now;
    int risingFrames = 0, floatFrames = 0;
    float handY = 1e9f; // the lowest forearm while the body is on its hands and knees
    float baseGap = 0.0f; // the furthest the centre of mass got from the nearest planted foot while the hips lifted
    // The ankle: the calf's far end, opposite its knee (from the knee joint's anchor in the calf as built).
    glm::vec3 ankleInCalf[2];
    for (int l = 0; l < 2; ++l) {
        const int calf = d.findBody(l ? "calf_r" : "calf_l");
        ankleInCalf[l] = glm::vec3(0.0f);
        for (const auto& j : d.joints)
            if (j.bodyB == calf && j.hinge) ankleInCalf[l] = -glm::vec3(glm::inverse(d.bodies[static_cast<size_t>(calf)].transform) * glm::vec4(j.anchor, 1.0f));
    }
    auto ankleOf = [&](int l) {
        return glm::vec3(now[static_cast<size_t>(d.findBody(l ? "calf_r" : "calf_l"))] * glm::vec4(ankleInCalf[l], 1.0f));
    };
    for (int f = 0; f < 900; ++f) {
        if (!w.ragdollTransforms(id, now)) break;
        if (r.physical()) {
            std::vector<glm::mat4> targets = clip;
            for (auto& m : targets) m[3] += glm::vec4(r.root(), 0.0f);
            r.update(1.0f / 60.0f, now, targets);
            if (r.physical()) w.driveRagdoll(id, r.drive());
        }
        if (r.state() == khy::PoweredRagdoll::State::Rising) {
            ++risingFrames;
            // Grounded (Kees 22:36: "floaty, not grounded"): with the hips off the floor, some limb (a hand, a shin or a foot, a thigh
            // for a knee) must be on it to carry them. Frames with the pelvis between 35 and 70 cm and nothing within 12 cm of the floor count.
            {
                float lowest = 1e9f;
                for (const char* n : { "calf_l", "calf_r", "lowerarm_l", "lowerarm_r", "thigh_l", "thigh_r" })
                    if (d.findBody(n) >= 0) {
                        const glm::vec3 c = glm::vec3(now[static_cast<size_t>(d.findBody(n))][3]);
                        float above = c.y - ((slab > 0.0f && c.z > 1.45f && c.z < 3.0f) ? slab : 0.0f); // height above the floor under that limb
                        if (n[0] == 'c') above -= 0.12f; // a calf standing flat-footed has its centre ~24 cm up (the model has no foot bodies): a calf at 24 cm is planted
                        lowest = std::min(lowest, above);
                    }
                const float py = now[static_cast<size_t>(d.findBody("pelvis"))][3].y;
                if (py > 0.35f && py < 0.70f && lowest > 0.12f) ++floatFrames; // (standing, a calf centre is 25 cm up: not counted from 70 cm)
            }
            // A base under the body (Kees 2026-11-26: "at least one leg should serve as a base, directly under you"): while the hips
            // lift (pelvis 45 to 80 cm up), the body's centre of mass is over a foot on the floor, not between a foot and a hand.
            {
                const float py = now[static_cast<size_t>(d.findBody("pelvis"))][3].y;
                if (py > 0.55f && py < 0.85f) {
                    glm::vec3 com(0.0f);
                    float mass = 0.0f;
                    for (size_t b = 0; b < d.bodies.size(); ++b) {
                        com += glm::vec3(now[b][3]) * d.bodies[b].mass;
                        mass += d.bodies[b].mass;
                    }
                    com /= std::max(mass, 1e-4f);
                    float nearest = 1e9f;
                    for (int l = 0; l < 2; ++l) {
                        const glm::vec3 ankle = ankleOf(l);
                        if (ankle.y > 0.15f + slab) continue; // a foot in the air is no base
                        nearest = std::min(nearest, glm::length(glm::vec2(com.x - ankle.x, com.z - ankle.z)));
                    }
                    baseGap = std::max(baseGap, nearest);
                    if (std::getenv("KHY_RISE_REPORT")) {
                        std::printf("base rise %.2f pelvis y %.2f z %.2f com y %.2f z %.2f", double(r.rise()), double(py), double(now[static_cast<size_t>(d.findBody("pelvis"))][3].z), double(com.y), double(com.z));
                        for (int l = 0; l < 2; ++l) {
                            const glm::vec3 ankle = ankleOf(l);
                            std::printf(" | ankle%d y %.2f z %.2f", l, double(ankle.y), double(ankle.z));
                        }
                        std::printf("\n");
                    }
                }
            }
            if (r.rise() > 0.3f && r.rise() < 0.55f) handY = std::min(handY, now[static_cast<size_t>(d.findBody("lowerarm_l"))][3].y);
            if (std::getenv("KHY_RISE_REPORT") && risingFrames % 5 == 1) {
                std::printf("rise f%d t %.2f rise %.2f:", risingFrames, double(r.rise()), double(r.rise()));
                for (size_t b = 0; b < now.size(); ++b)
                    if (d.bodies[b].name == "pelvis" || d.bodies[b].name == "calf_l" || d.bodies[b].name == "lowerarm_l" || d.bodies[b].name == "upperarm_l" || d.bodies[b].name == "torso" || d.bodies[b].name == "head")
                        std::printf(" %s y %.2f z %.2f |", d.bodies[b].name.c_str(), double(now[b][3].y), double(now[b][3].z));
                {
                    const auto dr = r.drive();
                    const size_t pb = static_cast<size_t>(d.findBody("pelvis")), cb = static_cast<size_t>(d.findBody("calf_l"));
                    if (dr.targets.size() > cb) std::printf(" | target pelvis y %.2f z %.2f calf y %.2f z %.2f assist %.2f", double(dr.targets[pb][3].y), double(dr.targets[pb][3].z), double(dr.targets[cb][3].y), double(dr.targets[cb][3].z), double(dr.assist));
                    const int kj = jointTo(d, "calf_l");
                    if (kj >= 0) std::printf(" | knee %.0f (limits %.0f..%.0f)", double(w.ragdollHingeAngle(id, kj)), double(d.joints[static_cast<size_t>(kj)].hingeMinDegrees), double(d.joints[static_cast<size_t>(kj)].hingeMaxDegrees));
                }
                std::printf("\n");
            }
        }
        w.step(1.0f / 60.0f);
    }
    EXPECT_GT(risingFrames, 0);
    std::printf("[ rise ] %s: %d of %d rising frames with the hips up and no limb near the floor\n", faceDownWanted ? "belly" : "back", floatFrames, risingFrames);
    EXPECT_LE(floatFrames, 12) << "the body hung in the air: nothing carried the hips";
    EXPECT_EQ(r.faceUp(), !faceDownWanted) << "the fall went the wrong way for this test";
    ASSERT_TRUE(w.ragdollTransforms(id, now));
    const auto at = [&](const char* n) { return glm::vec3(now[static_cast<size_t>(d.findBody(n))][3]); };
    std::printf("[ rise ] end: state %d head y %.2f pelvis z %.2f calf z %.2f\n", int(r.state()), double(at("head").y), double(at("pelvis").z), double(at("calf_l").z));
    EXPECT_EQ(r.state(), khy::PoweredRagdoll::State::Animated);
    EXPECT_GT(at("head").y, 1.4f) << "up and standing";
    EXPECT_LT(std::abs(at("pelvis").z - at("calf_l").z), slab > 0.0f ? 0.45f : 0.25f) << "the hips over the feet";
    if (slab > 0.0f) {
        EXPECT_GT(handY, slab + 0.05f) << "the forearms are on the raised floor, not in it";
    }
    std::printf("[ rise ] base: centre of mass at most %.2f m from a planted foot while the hips lifted\n", double(baseGap));
    std::printf("[ rise ] hands and knees: lowest forearm y %.3f (raised floor %.2f)\n", double(handY), double(slab));
}
} // namespace

TEST(JoltRagdoll, AFallenBodyRisesOnItsFeetNotInTheAir) { riseFrom(false); }

TEST(JoltRagdoll, AFallenBodyPushesOffWithItsHandsAndStandsInASecond) { riseFrom(false, 0.0f, true); }

TEST(JoltRagdoll, AFaceDownBodyGetsUpOnHandsAndKneesThenStands) { riseFrom(true); }

TEST(JoltRagdoll, AFaceDownBodyGetsUpInASecondToo) { riseFrom(true, 0.0f, true); }

TEST(JoltRagdoll, AFaceDownGetUpOntoARaisedFloorPutsTheHandsOnIt) { riseFrom(true, 0.12f); }

// Task 176: the reaction cases (from the souls-like devlog's list: hit from behind, from the side, guard hit, guard break, heavy blow,
// heavy chain, into the wall, folds around the impact, headshot, leg hit, arrow to the leg, heavy kick, backstab, sweep). One scripted blow (or two) on a standing active ragdoll;
// the numbers say what the body did. KHY_REACT_REPORT=1 prints a line per case.
namespace {
struct ReactCase {
    const char* name = "";
    const char* body = "torso";          // the struck body
    glm::vec3 push{0, 0, -3.0f};         // m/s, the blow's push (the attacker stands opposite)
    float brace = 0.0f;
    bool wall = false;                   // a wall 0.5 m behind the push
    float secondAt = -1.0f;              // s: a second blow of the same kind (a chain), < 0: none
};
struct ReactResult {
    khy::HitReaction first = khy::HitReaction::None, second = khy::HitReaction::None;
    int falls = 0;
    float pelvisDrop = 0.0f;
    float maxTilt = 0.0f, headAtEnd = 0.0f, shift = 0.0f, shiftAlong = 0.0f, foldAlong = 0.0f, intoWall = 0.0f, physicalFor = 0.0f;
    khy::PoweredRagdoll::State endState = khy::PoweredRagdoll::State::Animated;
    glm::vec3 headMove{0.0f};
};
ReactResult reactTo(const ReactCase& c) {
    ReactResult out;
    khy::RigidWorld w(single());
    ground(w);
    if (c.wall) {
        khy::RigidWorld::BodyDesc wall;
        wall.motion = khy::RigidWorld::Motion::Static;
        wall.halfExtents = glm::vec3(3.0f, 2.0f, 0.2f);
        wall.position = glm::vec3(0.0f, 2.0f, -0.7f);
        w.add(wall);
    }
    const khy::RagdollDesc d = humanoid(glm::vec3(0, 0.02f, 0));
    auto id = w.addRagdoll(d, glm::vec3(0.0f));
    if (!id) return out;
    khy::PoweredRagdoll r(d);
    r.setRoot(glm::vec3(0.0f), glm::vec3(0, 0, 1));
    r.plantFeet(glm::vec3(0.1f, 0.05f, 0.0f), glm::vec3(-0.1f, 0.05f, 0.0f));
    std::vector<glm::mat4> clip;
    clip.reserve(d.bodies.size());
    for (const auto& b : d.bodies) clip.push_back(b.transform);
    const int struck = d.findBody(c.body), pelvis = d.findBody("pelvis"), torso = d.findBody("torso"), head = d.findBody("head");
    const glm::vec3 along = glm::length(c.push) > 1e-4f ? glm::normalize(glm::vec3(c.push.x, 0.0f, c.push.z)) : glm::vec3(0, 0, -1);
    auto blow = [&]() {
        const khy::HitReaction rx = r.hit(struck, c.push, c.brace, false, -along * 1.5f);
        const auto bodies = w.ragdollBodies(id);
        for (size_t i = 0; i < r.pushes().size(); ++i)
            if (glm::length(r.pushes()[i]) > 1e-4f) w.addVelocity(bodies[i], r.pushes()[i]);
        return rx;
    };
    std::vector<glm::mat4> now;
    w.ragdollTransforms(id, now);
    const glm::vec3 head0(now[static_cast<size_t>(head)][3]);
    const float pelvis0 = now[static_cast<size_t>(pelvis)][3].y;
    out.first = blow();
    bool secondDone = c.secondAt < 0.0f;
    float t = 0.0f;
    for (int f = 0; f < 300; ++f) {
        if (!w.ragdollTransforms(id, now)) break;
        if (!secondDone && t >= c.secondAt) {
            out.second = blow();
            secondDone = true;
        }
        if (r.physical()) {
            std::vector<glm::mat4> targets = clip;
            for (auto& m : targets) m[3] += glm::vec4(r.root(), 0.0f);
            r.update(1.0f / 60.0f, now, targets);
            if (r.physical()) {
                w.driveRagdoll(id, r.drive());
                out.physicalFor = t;
            }
        }
        out.maxTilt = std::max(out.maxTilt, r.tilt());
        const glm::vec3 pel(now[static_cast<size_t>(pelvis)][3]), tor(now[static_cast<size_t>(torso)][3]);
        out.pelvisDrop = std::max(out.pelvisDrop, pelvis0 - pel.y);
        out.foldAlong = std::max(out.foldAlong, glm::dot(tor - pel, along));
        for (const glm::mat4& b : now) out.intoWall = std::max(out.intoWall, -(b[3].z + 0.5f)); // past the wall's face at z = -0.5
        w.step(1.0f / 60.0f);
        t += 1.0f / 60.0f;
    }
    if (w.ragdollTransforms(id, now)) {
        out.headAtEnd = now[static_cast<size_t>(head)][3].y;
        out.headMove = glm::vec3(now[static_cast<size_t>(head)][3]) - head0;
        const glm::vec3 pel(now[static_cast<size_t>(pelvis)][3]);
        out.shift = glm::length(glm::vec2(pel.x, pel.z));
        out.shiftAlong = glm::dot(glm::vec3(pel.x, 0, pel.z), along);
    }
    out.falls = r.falls();
    out.endState = r.state();
    if (std::getenv("KHY_REACT_REPORT"))
        std::printf("[ react ] %-26s first %d second %d falls %d tilt %.0f head %.2f shift %.2f along %.2f fold %.2f wall %.2f held %.2f drop %.2f state %d\n", c.name, int(out.first), int(out.second), out.falls,
                    double(out.maxTilt), double(out.headAtEnd), double(out.shift), double(out.shiftAlong), double(out.foldAlong), double(out.intoWall), double(out.physicalFor), double(out.pelvisDrop), int(out.endState));
    return out;
}
} // namespace

TEST(ReactionCases, EveryCaseReportsWhatTheBodyDid) {
    const ReactCase cases[] = {
        { "front stagger", "torso", { 0, 0, -3.0f } },
        { "from behind", "torso", { 0, 0, 3.0f } },
        { "from the side", "torso", { 3.0f, 0, 0 } },
        { "guard hit (braced)", "torso", { 0, 0, -3.0f }, 1.0f },
        { "guard break", "torso", { 0, 0, -8.0f }, 1.0f },
        { "heavy blow", "torso", { 0, 0, -6.0f } },
        { "heavy chain", "torso", { 0, 0, -3.0f }, 0.0f, false, 0.45f },
        { "into the wall", "torso", { 0, 0, -6.0f }, 0.0f, true },
        { "headshot", "head", { 0, 0, -3.0f } },
        { "leg hit", "calf_l", { 0, 0, -4.0f } },
        { "belly folds", "pelvis", { 0, 0, -3.0f } },
        // More of the souls-like devlog's cases (task 176), reported for the film and the tuning (KHY_REACT_REPORT=1).
        { "arrow to the leg", "calf_r", { 0, 0, -1.5f } },
        { "heavy kick", "pelvis", { 0, 0, -7.0f } },
        { "backstab", "torso", { 0, 0, 5.0f } },
        { "sweep", "calf_l", { 6.0f, 0, 0 } },
    };
    for (const ReactCase& c : cases) reactTo(c);
    // A blow on a leg buckles the knee (2026-11-25): the hips sink well below a plain stagger's 5 cm, and it is up again, standing, at the end.
    const ReactResult leg = reactTo(cases[9]);
    EXPECT_GT(leg.pelvisDrop, 0.12f) << "the knee gives way";
    EXPECT_LT(leg.pelvisDrop, 0.5f) << "...to one knee, not a fall";
    EXPECT_EQ(leg.falls, 0);
    EXPECT_GT(leg.headAtEnd, 1.5f) << "up again";
    const ReactResult torso = reactTo(cases[0]);
    EXPECT_LT(torso.pelvisDrop, 0.1f) << "a plain stagger does not buckle";
}
