#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/BodyClipping.h"
#include "khy/BodyShape.h"
#include "khy/Equipment.h"
#include "khy/Interactions.h"
#include "khy/RiderPose.h"
#include "khy/Text.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <utility>

// Body awareness and equipment on the UAL mannequin (CC0, shipped in
// assets/animations): the body shape fitted to its mesh, arms that stay
// out of it, palms, fingers that close on a handle, items in slots.

namespace {

using khy::ModelData;
using khy::Pose;

const ModelData& ual() {
    static const ModelData m = [] {
        namespace fs = std::filesystem;
        const fs::path p = fs::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
        return fs::exists(p) ? khy::loadModel(p.string()) : ModelData{};
    }();
    return m;
}

#define NEED_UAL()                                                            \
    if (ual().bones.empty() || ual().meshes.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing"

// A standing pose: the idle clip's first frame (the rest pose is a T-pose).
Pose idlePose(const khy::AnimationSet& set) {
    Pose p = set.restPose();
    for (size_t i = 0; i < ual().animations.size(); ++i)
        if (const std::string& n = ual().animations[i].name; n == "Idle_Loop" || n.ends_with("|Idle_Loop")) {
            set.sample(static_cast<int>(i), 0.0f, true, p);
            break;
        }
    return p;
}

struct Arms {
    khy::HumanArm arm[2];
    Arms() {
        const khy::TwoBoneChain l = khy::findChain(ual(), "upperarm_l", "lowerarm_l", "hand_l");
        const khy::TwoBoneChain r = khy::findChain(ual(), "upperarm_r", "lowerarm_r", "hand_r");
        arm[0] = khy::makeHumanArm(ual(), l, r);
        arm[1] = khy::makeHumanArm(ual(), r, l);
    }
};

glm::vec3 pos(const std::vector<glm::mat4>& w, int b) { return glm::vec3(w[static_cast<size_t>(b)][3]); }

} // namespace

TEST(BodyShape, CapsuleOverlap) {
    const khy::Capsule a{ { 0, 0, 0 }, { 1, 0, 0 }, 0.1f }, b{ { 0.5f, 0.15f, -1 }, { 0.5f, 0.15f, 1 }, 0.1f };
    glm::vec3 push;
    EXPECT_NEAR(khy::capsuleOverlap(a, b, push), 0.05f, 1e-5f);
    EXPECT_NEAR(push.y, -1.0f, 1e-5f); // a is below b
    const khy::Capsule far{ { 0, 1, 0 }, { 1, 1, 0 }, 0.1f };
    EXPECT_LT(khy::capsuleOverlap(a, far, push), 0.0f);
}

TEST(BodyShape, FitsTheMannequinsMesh) {
    NEED_UAL();
    const khy::BodyShape body = khy::BodyShape::fit(ual());
    ASSERT_TRUE(body.valid());
    for (khy::BodyPart p : { khy::BodyPart::Pelvis, khy::BodyPart::Belly, khy::BodyPart::Chest, khy::BodyPart::UpperChest, khy::BodyPart::Head,
                             khy::BodyPart::ThighL, khy::BodyPart::ThighR, khy::BodyPart::UpperArmL, khy::BodyPart::ForearmR, khy::BodyPart::HandR }) {
        const khy::BodyShape::Part* part = body.part(p);
        ASSERT_NE(part, nullptr) << khy::bodyPartName(p);
        EXPECT_GT(part->radius, 0.02f) << khy::bodyPartName(p);
        EXPECT_LT(part->radius, 0.2f) << khy::bodyPartName(p);
    }
    // A torso no wider than the shoulders, and the torso's capsules touch
    // one another (no gap an elbow could slip through).
    const Pose rest = khy::AnimationSet(ual()).restPose();
    const std::vector<glm::mat4> w = khy::poseToModel(ual(), rest);
    const khy::Capsule chest = body.posed(*body.part(khy::BodyPart::Chest), w);
    const float shoulders = glm::length(pos(w, ual().findBone("upperarm_l")) - pos(w, ual().findBone("upperarm_r")));
    EXPECT_LT(glm::length(chest.b - chest.a) + 2.0f * chest.radius, shoulders * 1.2f);
    const khy::BodyPart torso[4] = { khy::BodyPart::Pelvis, khy::BodyPart::Belly, khy::BodyPart::Chest, khy::BodyPart::UpperChest };
    for (int i = 0; i < 3; ++i) {
        glm::vec3 d;
        EXPECT_GT(khy::capsuleOverlap(body.posed(*body.part(torso[i]), w), body.posed(*body.part(torso[i + 1]), w), d), 0.0f)
            << khy::bodyPartName(torso[i]) << " / " << khy::bodyPartName(torso[i + 1]);
    }
}

TEST(BodyShape, AnimatedArmsAreNotInsideTheBody) {
    NEED_UAL();
    // The fit mustn't be fat: arms hanging in the idle clip already clear it.
    const khy::BodyShape body = khy::BodyShape::fit(ual());
    const khy::AnimationSet set(ual());
    const Arms arms;
    const std::vector<glm::mat4> w = khy::poseToModel(ual(), idlePose(set));
    for (int s = 0; s < 2; ++s) EXPECT_LT(khy::armPenetration(w, arms.arm[s], body), 0.01f) << "arm " << s;
}

TEST(BodyShape, ArmGoesRoundTheBodyNotThroughIt) {
    NEED_UAL();
    const khy::BodyShape body = khy::BodyShape::fit(ual());
    const khy::AnimationSet set(ual());
    const Arms arms;
    const Pose start = idlePose(set);
    const std::vector<glm::mat4> w = khy::poseToModel(ual(), start);
    const glm::vec3 fwd = khy::modelForward(ual()), up(0, 1, 0);
    const glm::vec3 left = glm::normalize(glm::cross(up, fwd));
    const glm::vec3 pelvis = pos(w, ual().findBone("pelvis"));
    const glm::vec3 chest = pos(w, ual().findBone("spine_02"));
    // Hands aimed across the body: the other hip, the other flank, the
    // other shoulder, round the back. Plain IK takes the straight way
    // through the body for some of them.
    const glm::vec3 goals[] = {
        pelvis + left * 0.18f + up * 0.15f, pelvis + left * 0.2f + fwd * 0.05f, chest + left * 0.2f + up * 0.15f + fwd * 0.05f,
        chest + left * 0.1f - fwd * 0.2f, pelvis + fwd * 0.1f, chest + left * 0.25f,
    };
    float worstPlain = 0.0f;
    for (int side = 0; side < 2; ++side) {
        const float mirror = side == 1 ? 1.0f : -1.0f; // the right arm reaches to the left, and the left arm to the right
        for (glm::vec3 g : goals) {
            g.x = pelvis.x + (g.x - pelvis.x) * mirror;
            khy::ArmGoal goal;
            goal.hand = g;
            Pose plain = start;
            khy::solveHumanArm(ual(), plain, arms.arm[side], goal);
            worstPlain = std::max(worstPlain, khy::armPenetration(khy::poseToModel(ual(), plain), arms.arm[side], body));
            Pose aware = start;
            const khy::BodyAvoidResult r = khy::solveHumanArm(ual(), aware, arms.arm[side], goal, body);
            EXPECT_LT(r.penetration, 0.005f) << "arm " << side << " to " << g.x << " " << g.y << " " << g.z;
            EXPECT_LT(khy::armPenetration(khy::poseToModel(ual(), aware), arms.arm[side], body), 0.005f);
            // ... and the hand stays by the body, not wandering off.
            float gap = 1e9f;
            for (const khy::BodyShape::Part& part : body.parts()) {
                if (khy::isArmPart(part.part, true) || khy::isArmPart(part.part, false)) continue;
                glm::vec3 d;
                gap = std::min(gap, -khy::capsuleOverlap({ r.arm.hand, r.arm.hand, 0.0f }, body.posed(part, w), d));
            }
            EXPECT_LT(gap, 0.3f) << "arm " << side << " to " << g.x << " " << g.y << " " << g.z;
        }
    }
    EXPECT_GT(worstPlain, 0.03f); // the problem this solves
}

TEST(BodyShape, HandAimedIntoTheBodyStopsAtItsSurface) {
    NEED_UAL();
    const khy::BodyShape body = khy::BodyShape::fit(ual());
    const khy::AnimationSet set(ual());
    const Arms arms;
    Pose p = idlePose(set);
    const std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
    khy::ArmGoal goal;
    goal.hand = pos(w, ual().findBone("spine_02")); // the middle of the chest
    const khy::BodyAvoidResult r = khy::solveHumanArm(ual(), p, arms.arm[0], goal, body);
    EXPECT_TRUE(r.moved);
    EXPECT_LT(r.penetration, 0.005f);
}

TEST(BodyShape, HeldThingsStayOutOfTheBody) {
    NEED_UAL();
    const khy::BodyShape body = khy::BodyShape::fit(ual());
    const khy::AnimationSet set(ual());
    const Arms arms;
    Pose p = idlePose(set);
    const std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
    // A stick held in the right hand pointing across the belly.
    const int hand = arms.arm[1].chain.end;
    const glm::mat4 handW = w[static_cast<size_t>(hand)];
    const glm::vec3 fwd = khy::modelForward(ual());
    const glm::vec3 left = glm::normalize(glm::cross(glm::vec3(0, 1, 0), fwd));
    const glm::mat4 inv = glm::inverse(handW);
    khy::BodyAvoid avoid;
    const glm::vec3 grip = pos(w, hand);
    avoid.held.push_back({ glm::vec3(inv * glm::vec4(grip, 1.0f)), glm::vec3(inv * glm::vec4(grip + left * 0.7f, 1.0f)), 0.02f });
    khy::ArmGoal goal;
    goal.hand = grip + fwd * 0.05f;
    glm::mat3 rot(handW);
    for (int i = 0; i < 3; ++i) rot[i] = glm::normalize(rot[i]);
    goal.handRotation = glm::quat_cast(rot); // keeps pointing across
    Pose plain = p;
    khy::solveHumanArm(ual(), plain, arms.arm[1], goal);
    EXPECT_GT(khy::armPenetration(khy::poseToModel(ual(), plain), arms.arm[1], body, avoid), 0.02f);
    const khy::BodyAvoidResult r = khy::solveHumanArm(ual(), p, arms.arm[1], goal, body, avoid);
    EXPECT_TRUE(r.moved);
    EXPECT_LT(r.penetration, 0.005f);
}

// ---------------------------------------------------------------------
// Hands and equipment

TEST(Equipment, PalmIsInTheHandFacingWhereTheFingersCurl) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    const std::vector<glm::mat4> w = khy::poseToModel(ual(), idlePose(set));
    for (int s = 0; s < 2; ++s) {
        const khy::HandRig h = khy::makeHandRig(ual(), s == 0);
        ASSERT_TRUE(h.valid());
        const glm::mat4 palm = w[static_cast<size_t>(h.hand)] * h.palm;
        const glm::vec3 wrist = pos(w, h.hand), knuckle = pos(w, h.finger[1][0]);
        const glm::vec3 c = glm::vec3(palm[3]);
        // Between the wrist and the knuckles, near the hand.
        const float t = glm::dot(c - wrist, knuckle - wrist) / glm::dot(knuckle - wrist, knuckle - wrist);
        EXPECT_GT(t, 0.4f);
        EXPECT_LT(t, 0.9f);
        EXPECT_LT(glm::length(c - wrist), h.knuckles * 1.1f);
        // The relaxed idle hand curls its fingers toward the palm's side.
        const glm::vec3 n = glm::normalize(glm::vec3(palm[2]));
        const glm::vec3 tip = pos(w, h.finger[1][2]);
        EXPECT_GT(glm::dot(tip - knuckle, n), 0.0f) << (s == 0 ? "left" : "right");
    }
}

TEST(Equipment, FingersCloseOnAHandleWithoutGoingThroughIt) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    for (int s = 0; s < 2; ++s) {
        Pose p = set.restPose();
        const khy::HandRig h = khy::makeHandRig(ual(), s == 0);
        const std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
        const glm::mat4 palm = w[static_cast<size_t>(h.hand)] * h.palm;
        const float radius = 0.016f;
        const glm::vec3 axis = glm::normalize(glm::vec3(palm[1])), centre = glm::vec3(palm[3]) + glm::normalize(glm::vec3(palm[2])) * radius;
        khy::GripSurface surface;
        surface.capsules.push_back({ centre - axis * 0.08f, centre + axis * 0.08f, radius });
        khy::wrapFingers(ual(), p, h, surface);
        const std::vector<glm::mat4> after = khy::poseToModel(ual(), p);
        for (int f = 0; f < 4; ++f) {
            // Closed: the middle joint well bent, and no segment inside the handle.
            const glm::vec3 a = pos(after, h.finger[f][0]), b = pos(after, h.finger[f][1]), c = pos(after, h.finger[f][2]);
            const float bend = glm::degrees(std::acos(glm::clamp(glm::dot(glm::normalize(b - a), glm::normalize(c - b)), -1.0f, 1.0f)));
            // The index lies nearest where the handle leaves the hand: it wraps least.
            EXPECT_GT(bend, f == 0 ? 15.0f : 35.0f) << "finger " << f;
            for (const auto& [p0, p1] : { std::pair{ a, b }, std::pair{ b, c } }) {
                glm::vec3 d;
                EXPECT_LT(khy::capsuleOverlap({ p0, p1, h.fingerRadius }, surface.capsules[0], d), 0.003f) << "finger " << f;
            }
        }
    }
}

// Grip kinds and boxes: pinch closes the thumb, index and middle finger only, trigger leaves the index finger out, a box stops the fingers.
TEST(Equipment, GripKindsChooseWhichFingersClose) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    const khy::HandRig h = khy::makeHandRig(ual(), false);
    ASSERT_TRUE(h.valid());
    auto bendOf = [&](const float* fingerClose, int f) {
        Pose p = set.restPose();
        const std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
        const glm::mat4 palm = w[static_cast<size_t>(h.hand)] * h.palm;
        const float radius = 0.016f;
        const glm::vec3 axis = glm::normalize(glm::vec3(palm[1])), centre = glm::vec3(palm[3]) + glm::normalize(glm::vec3(palm[2])) * radius;
        khy::GripSurface surface;
        surface.capsules.push_back({ centre - axis * 0.08f, centre + axis * 0.08f, radius });
        khy::wrapFingers(ual(), p, h, surface, 1.0f, 1.0f, fingerClose);
        const std::vector<glm::mat4> after = khy::poseToModel(ual(), p);
        const glm::vec3 a = pos(after, h.finger[f][0]), b = pos(after, h.finger[f][1]), c = pos(after, h.finger[f][2]);
        return glm::degrees(std::acos(glm::clamp(glm::dot(glm::normalize(b - a), glm::normalize(c - b)), -1.0f, 1.0f)));
    };
    const float power[4] = { 1, 1, 1, 1 }, pinch[4] = { 1, 1, 0, 0 }, trigger[4] = { 0, 1, 1, 1 };
    EXPECT_GT(bendOf(power, 3), bendOf(pinch, 3) + 20.0f) << "the little finger closes for power, not for pinch";
    EXPECT_GT(bendOf(power, 0), bendOf(trigger, 0) + 10.0f) << "the index finger closes for power, not for trigger";
    EXPECT_NEAR(bendOf(trigger, 1), bendOf(power, 1), 1.0f) << "the other fingers close the same";
}

TEST(Equipment, FingersStopAtABox) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    const khy::HandRig h = khy::makeHandRig(ual(), false);
    Pose p = set.restPose();
    const std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
    const glm::mat4 palm = w[static_cast<size_t>(h.hand)] * h.palm;
    khy::GripSurface surface;
    khy::GripSurface::Box box;
    box.frame = glm::translate(glm::mat4(1.0f), glm::vec3(palm[3]) + glm::normalize(glm::vec3(palm[2])) * 0.03f);
    box.half = glm::vec3(0.05f, 0.05f, 0.025f);
    surface.boxes.push_back(box);
    khy::wrapFingers(ual(), p, h, surface);
    const std::vector<glm::mat4> after = khy::poseToModel(ual(), p);
    const glm::mat4 inv = glm::inverse(box.frame);
    for (int f = 1; f < 3; ++f)
        for (int j = 0; j < 3; ++j) {
            const glm::vec3 q = glm::vec3(inv * glm::vec4(pos(after, h.finger[f][j]), 1.0f));
            const glm::vec3 d = glm::max(glm::abs(q) - box.half, glm::vec3(0.0f));
            EXPECT_GT(glm::length(d), h.fingerRadius * 0.6f) << "finger " << f << " joint " << j << " went into the box";
        }
}

TEST(Equipment, TwoFingerSyntyRigSharesOneChain) {
    NEED_UAL();
    khy::ModelData m = ual();
    // Rename like Synty POLYGON: IndexFinger_0N, one Finger_0N for the other
    // three, no ring or pinky bones.
    for (auto& b : m.bones) {
        std::string& n = b.name;
        for (int k = 1; k <= 3; ++k) {
            const std::string num = "_0" + std::to_string(k);
            if (n.rfind("index" + num, 0) == 0) n = "IndexFinger" + num + n.substr(n.find(num) + 3);
            else if (n.rfind("middle" + num, 0) == 0) n = "Finger" + num + n.substr(n.find(num) + 3);
            else if (n.rfind("ring" + num, 0) == 0 || n.rfind("pinky" + num, 0) == 0) n = "Unused" + n;
        }
    }
    const khy::HandRig h = khy::makeHandRig(m, false);
    ASSERT_GE(h.finger[0][0], 0) << "IndexFinger found";
    ASSERT_GE(h.finger[1][0], 0) << "Finger found as the middle";
    EXPECT_EQ(h.finger[2][0], h.finger[1][0]) << "ring shares the chain";
    EXPECT_EQ(h.finger[3][0], h.finger[1][0]) << "pinky shares the chain";
    EXPECT_GT(h.knuckles, 0.0f) << "a palm, not the no-fingers fallback";
    const khy::AnimationSet set(m);
    khy::Pose p = set.restPose();
    khy::wrapFingers(m, p, h, khy::GripSurface{});
    const std::vector<glm::mat4> rest = khy::poseToModel(m, set.restPose()), after = khy::poseToModel(m, p);
    EXPECT_GT(glm::length(pos(after, h.finger[1][2]) - pos(rest, h.finger[1][2])), 0.005f) << "the shared chain curls";
}

TEST(Equipment, ItemGoesWhereTheHandHoldsIt) {
    NEED_UAL();
    khy::Equipment eq(ual());
    ASSERT_TRUE(eq.valid());
    khy::Equippable stick;
    stick.name = "stick";
    stick.grips.push_back({ "main", glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.1f, 0.0f)), 0.015f, 0.05f });
    stick.shape.push_back({ { 0, 0, 0 }, { 0, 0.8f, 0 }, 0.02f });
    EXPECT_FALSE(eq.equip(khy::EquipSlot::Back, stick)); // hands only
    ASSERT_TRUE(eq.equip(khy::EquipSlot::RightHand, stick));
    // Where the hand must be for the stick to be at `want`; put the hand
    // there and the stick comes out at `want`.
    const glm::mat4 want = glm::translate(glm::mat4(1.0f), glm::vec3(0.3f, 1.1f, 0.4f)) * glm::rotate(glm::mat4(1.0f), 0.7f, glm::vec3(1, 0, 0));
    const glm::mat4 hand = eq.handFor(1, stick, 0, want);
    std::vector<glm::mat4> w = khy::poseToModel(ual(), khy::AnimationSet(ual()).restPose());
    w[static_cast<size_t>(eq.hand(1).hand)] = hand;
    const glm::mat4 got = eq.itemTransform(khy::EquipSlot::RightHand, w);
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 3; ++r) EXPECT_NEAR(got[c][r], want[c][r], 1e-4f);
    // The handle's axis is a handle's radius out from the palm's skin.
    const glm::mat4 palm = hand * eq.hand(1).palm;
    const glm::vec3 handle = glm::vec3(got * glm::vec4(0.0f, 0.1f, 0.0f, 1.0f));
    EXPECT_NEAR(glm::length(handle - glm::vec3(palm[3])), 0.015f, 1e-4f);
    EXPECT_EQ(eq.heldShape(1).size(), 1u);
    // Worn places exist on the body.
    EXPECT_TRUE(eq.socket(khy::EquipSlot::Back).valid());
    EXPECT_TRUE(eq.socket(khy::EquipSlot::HipLeft).valid());
}

// ---------------------------------------------------------------------
// Keeping the bones' model-space transforms up to date branch by branch
// (khy::updateModelBelow, task PF2b) gives the same bits as computing
// every bone again.

namespace {

bool sameBits(const std::vector<glm::mat4>& a, const std::vector<glm::mat4>& b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(glm::mat4)) == 0;
}

bool sameBits(const Pose& a, const Pose& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (std::memcmp(&a[i].t, &b[i].t, sizeof(glm::vec3)) != 0 || std::memcmp(&a[i].r, &b[i].r, sizeof(glm::quat)) != 0 ||
            std::memcmp(&a[i].s, &b[i].s, sizeof(glm::vec3)) != 0)
            return false;
    return true;
}

} // namespace

TEST(AnimRig, UpdateModelBelowIsPoseToModelToTheBit) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    Pose p = idlePose(set);
    std::vector<glm::mat4> world = khy::poseToModel(ual(), p);
    const int bones = static_cast<int>(ual().bones.size());
    // Turn a bone here and there (the root, a spine, an arm, a finger,
    // the last bone), keeping `world` by its branch only each time.
    for (int b : { 0, 1, ual().findBone("spine_02"), ual().findBone("upperarm_r"), ual().findBone("index_02_l"), bones - 1 }) {
        if (b < 0) continue;
        p[static_cast<size_t>(b)].r = glm::normalize(p[static_cast<size_t>(b)].r * glm::angleAxis(0.3f, glm::normalize(glm::vec3(1, 2, 3))));
        p[static_cast<size_t>(b)].t += glm::vec3(0.001f, -0.002f, 0.003f);
        khy::updateModelBelow(ual(), p, b, world);
        EXPECT_TRUE(sameBits(world, khy::poseToModel(ual(), p))) << "after bone " << ual().bones[static_cast<size_t>(b)].name;
    }
    // -1: every bone, into an empty vector.
    std::vector<glm::mat4> fresh;
    khy::updateModelBelow(ual(), p, -1, fresh);
    EXPECT_TRUE(sameBits(fresh, khy::poseToModel(ual(), p)));
}

TEST(BodyShape, KeptBonesGiveTheSameArmToTheBit) {
    NEED_UAL();
    const khy::BodyShape body = khy::BodyShape::fit(ual());
    const khy::AnimationSet set(ual());
    const Arms arms;
    const Pose start = idlePose(set);
    const std::vector<glm::mat4> w0 = khy::poseToModel(ual(), start);
    const glm::vec3 fwd = khy::modelForward(ual());
    const glm::vec3 left = glm::normalize(glm::cross(glm::vec3(0, 1, 0), fwd));
    const glm::vec3 chest = (pos(w0, arms.arm[0].chain.upper) + pos(w0, arms.arm[1].chain.upper)) * 0.5f;
    khy::BodyAvoid holding;
    holding.held.push_back({ glm::vec3(0.0f), glm::vec3(0.0f, 0.5f, 0.0f), 0.02f }); // a stick out of the palm
    // Goals in front, into the chest, across the body, up past the head.
    const glm::vec3 goals[] = { chest + fwd * 0.45f, chest + fwd * 0.05f, chest + left * 0.3f + fwd * 0.15f, chest + glm::vec3(0, 0.6f, 0) + fwd * 0.1f };
    for (int side = 0; side < 2; ++side)
        for (const glm::vec3& g : goals)
            for (const khy::BodyAvoid& avoid : { khy::BodyAvoid{}, holding }) {
                khy::ArmGoal goal;
                goal.hand = g;
                goal.handRotation = glm::angleAxis(0.4f, glm::normalize(glm::vec3(0.2f, 1.0f, 0.1f)));
                Pose a = start, b = start;
                khy::BodyAvoidState sa, sb;
                const khy::BodyAvoidResult ra = khy::solveHumanArm(ual(), a, arms.arm[side], goal, body, avoid, &sa);
                std::vector<glm::mat4> world = w0;
                const khy::BodyAvoidResult rb = khy::solveHumanArm(ual(), b, arms.arm[side], goal, body, avoid, &sb, khy::ArmLimits{}, world);
                EXPECT_TRUE(sameBits(a, b)) << "side " << side;
                EXPECT_TRUE(sameBits(world, khy::poseToModel(ual(), b))) << "side " << side;
                EXPECT_EQ(std::memcmp(&ra.arm.hand, &rb.arm.hand, sizeof(glm::vec3)), 0);
                EXPECT_EQ(std::memcmp(&ra.penetration, &rb.penetration, sizeof(float)), 0);
                EXPECT_EQ(std::memcmp(&sa.swivel, &sb.swivel, sizeof(float)), 0);
            }
    // Two-bone IK on a leg, and fingers closing on a handle, the same way.
    const khy::TwoBoneChain leg = khy::findChain(ual(), "thigh_l", "calf_l", "foot_l");
    Pose a = start, b = start;
    const glm::vec3 foot = pos(w0, leg.end) + glm::vec3(0.05f, 0.2f, 0.1f);
    khy::solveTwoBone(ual(), a, leg, foot, foot + fwd, 1.0f);
    std::vector<glm::mat4> world = w0;
    khy::solveTwoBone(ual(), b, leg, foot, foot + fwd, 1.0f, world);
    EXPECT_TRUE(sameBits(a, b));
    EXPECT_TRUE(sameBits(world, khy::poseToModel(ual(), b)));
    const khy::HandRig h = khy::makeHandRig(ual(), false);
    const glm::mat4 palm = w0[static_cast<size_t>(h.hand)] * h.palm;
    khy::GripSurface surface;
    const glm::vec3 axis = glm::normalize(glm::vec3(palm[1])), centre = glm::vec3(palm[3]) + glm::normalize(glm::vec3(palm[2])) * 0.016f;
    surface.capsules.push_back({ centre - axis * 0.08f, centre + axis * 0.08f, 0.016f });
    a = start;
    b = start;
    world = w0;
    khy::wrapFingers(ual(), a, h, surface);
    khy::wrapFingers(ual(), b, h, surface, 1.0f, 1.0f, world);
    EXPECT_TRUE(sameBits(a, b));
    EXPECT_TRUE(sameBits(world, khy::poseToModel(ual(), b)));
}

TEST(Equipment, EditorGripChoicesReachTheGrip) {
    khy::interact::Entry e;
    khy::ItemGrip g;
    EXPECT_FALSE(khy::applyInteractionGrip(e, g)) << "nothing said, nothing changed";
    khy::interact::Shape sh;
    sh.hand = khy::interact::Hand::Trigger;
    e.shapes.push_back(sh);
    e.gripBlocks.push_back({ { 0.0f, 0.1f, 0.0f }, { 0.02f, 0.05f, 0.01f } });
    ASSERT_TRUE(khy::applyInteractionGrip(e, g));
    EXPECT_EQ(g.kind, khy::ItemGrip::Kind::Trigger);
    ASSERT_EQ(g.boxes.size(), 1u);
    EXPECT_FLOAT_EQ(g.boxes[0].centre.y, 0.1f);
    EXPECT_FLOAT_EQ(g.boxes[0].half.z, 0.01f);
}

// Make interaction's hands (Kees 2026-11-30: the fingers a best guess, flush on the handle): a body standing at a
// wheelbarrow-like handle lies its palm on it, the handle along the palm, and the fingers close round it without going in.
TEST(RiderPose, AHandClosesOnATurnedGrabShape) {
    NEED_UAL();
    // At the hanging hands' height, and lower (a wheelbarrow's handles resting on its legs: the knees bend).
    for (const float height : { 0.85f, 0.6f }) {
    std::map<std::string, khy::interact::Entry> all;
    std::string why;
    ASSERT_TRUE(khy::interact::fromJson(R"({"barrow": {"shapes": [
        {"name": "stand", "kind": "use", "pos": [0, 0, -1.15]},
        {"name": "hand_l", "kind": "grab", "pos": [0.24, 0.85, -1.05], "rot": [0, 90, 90], "half": [0.02, 0.08, 0.02]},
        {"name": "hand_r", "kind": "grab", "pos": [-0.24, 0.85, -1.05], "rot": [0, -90, 90], "half": [0.02, 0.08, 0.02]}]}})",
                                        all, &why))
        << why;
    for (khy::interact::Shape& shape : all["barrow"].shapes)
        if (shape.name != "stand") shape.position.y = height;
    const khy::VehicleRiderPoints points = khy::riderPoints(glm::mat4(1.0f), &all["barrow"], {});
    ASSERT_TRUE(points.handTurned[0] && points.handTurned[1]);
    const khy::RiderRig rig(ual(), "", true);
    const glm::mat4 inBody = glm::inverse(rig.place(points));
    const std::vector<glm::mat4> w = rig.bones(points);
    for (int s = 0; s < 2; ++s) {
        const khy::HandRig h = khy::makeHandRig(ual(), s == 0);
        const glm::vec3 grip = glm::vec3(inBody * glm::vec4(points.hand[s], 1.0f));
        const glm::vec3 axis = glm::normalize(glm::mat3(inBody) * points.handFrame[s][1]);
        const glm::mat4 palm = w[static_cast<size_t>(h.hand)] * h.palm;
        // The palm on the handle's skin, the handle along it.
        const glm::vec3 off = glm::vec3(palm[3]) - grip;
        const float across = glm::length(off - axis * glm::dot(off, axis));
        EXPECT_NEAR(across, 0.02f, 0.01f) << "side " << s << " height " << height;
        EXPECT_GT(std::abs(glm::dot(glm::normalize(glm::vec3(palm[1])), axis)), 0.9f) << "side " << s;
        {
            const glm::vec3 toAxis = -(off - axis * glm::dot(off, axis));
            EXPECT_GT(glm::dot(glm::normalize(glm::vec3(palm[2])), glm::normalize(toAxis)), 0.8f) << "side " << s << ": the palm faces the handle";
        }
        const khy::Capsule handle{ grip - axis * 0.08f, grip + axis * 0.08f, 0.02f };
        for (int f = 0; f < 4; ++f) {
            const glm::vec3 a = pos(w, h.finger[f][0]), b = pos(w, h.finger[f][1]), c = pos(w, h.finger[f][2]);
            for (const auto& [p0, p1] : { std::pair{ a, b }, std::pair{ b, c } }) {
                glm::vec3 d;
                EXPECT_LT(khy::capsuleOverlap({ p0, p1, h.fingerRadius }, handle, d), 0.004f) << "side " << s << " finger " << f << " height " << height;
            }
            // Closed round it: the last joint near the handle, not out in the air (the hand may give a few millimetres
            // to keep the arm out of the body, BodyAvoid::maxShift, and the fingers with it).
            const glm::vec3 toC = c - grip;
            EXPECT_LT(glm::length(toC - axis * glm::dot(toC, axis)), 0.02f + 0.04f) << "side " << s << " finger " << f;
        }
    }
    // The feet stay on the ground.
    for (const char* foot : { "foot_l", "foot_r" }) {
        const int b = ual().findBone(foot);
        ASSERT_GE(b, 0) << foot;
        const glm::vec3 at = pos(w, b);
        EXPECT_LT(std::abs(at.y), 0.2f) << foot << " height " << height;
    }
    }
}

// Both hands on a wheelbarrow's handles, from low (resting on its legs) to chest height: the shoulders square up to the
// grips (the standing clip's chest is turned, which kept the right shoulder 12 cm back and its upper arm in the chest)
// and the body clips nowhere (Kees: clipping is a bug).
TEST(RiderPose, TwoHandGripsSquareTheShouldersAndNothingClips) {
    NEED_UAL();
    std::map<std::string, khy::interact::Entry> all;
    std::string why;
    ASSERT_TRUE(khy::interact::fromJson(R"({"barrow": {"shapes": [
        {"name": "stand", "kind": "use", "pos": [0, 0, -1.15]},
        {"name": "hand_l", "kind": "grab", "pos": [0.27, 0.55, -0.8], "rot": [0, 90, 90], "half": [0.02, 0.08, 0.02]},
        {"name": "hand_r", "kind": "grab", "pos": [-0.27, 0.55, -0.8], "rot": [0, -90, 90], "half": [0.02, 0.08, 0.02]}]}})",
                                        all, &why))
        << why;
    const khy::RiderRig rig(ual(), "", true);
    const khy::BodyCapsules body = khy::measureBodyCapsules(ual());
    const int shoulder[2] = { ual().findBone("upperarm_l"), ual().findBone("upperarm_r") };
    ASSERT_GE(shoulder[0], 0);
    ASSERT_GE(shoulder[1], 0);
    for (const float height : { 0.55f, 0.7f, 0.85f, 1.0f }) {
        for (khy::interact::Shape& shape : all["barrow"].shapes)
            if (shape.name != "stand") shape.position.y = height;
        const khy::VehicleRiderPoints points = khy::riderPoints(glm::mat4(1.0f), &all["barrow"], {});
        const std::vector<glm::mat4> w = rig.bones(points);
        EXPECT_LT(std::abs(pos(w, shoulder[0]).z - pos(w, shoulder[1]).z), 0.03f) << "the shoulders square to the grips, height " << height;
        for (const khy::BodyClip& c : khy::findBodyClipping(body, w))
            ADD_FAILURE() << ual().bones[size_t(c.a)].name << " clips " << ual().bones[size_t(c.b)].name << " by " << c.share << " at height " << height;
    }
}

// The walk on top of a held pose (Kees 2026-11-30: "the walk cycle on top"): pushing a wheelbarrow along, the legs walk
// (the feet pass each other), the hands stay on the handles, nothing clips, and 0 m/s stands as before.
TEST(RiderPose, TheLegsWalkUnderAHeldPose) {
    NEED_UAL();
    std::map<std::string, khy::interact::Entry> all;
    std::string why;
    ASSERT_TRUE(khy::interact::fromJson(R"({"barrow": {"shapes": [
        {"name": "stand", "kind": "use", "pos": [0, 0, -1.1]},
        {"name": "hand_l", "kind": "grab", "pos": [0.27, 0.85, -0.82], "rot": [0, 90, 90], "half": [0.02, 0.08, 0.02]},
        {"name": "hand_r", "kind": "grab", "pos": [-0.27, 0.85, -0.82], "rot": [0, -90, 90], "half": [0.02, 0.08, 0.02]}]}})",
                                        all, &why))
        << why;
    khy::VehicleRiderPoints points = khy::riderPoints(glm::mat4(1.0f), &all["barrow"], {});
    const khy::RiderRig rig(ual(), "", true);
    const khy::BodyCapsules body = khy::measureBodyCapsules(ual());
    const glm::mat4 inBody = glm::inverse(rig.place(points));
    const int foot[2] = { ual().findBone("foot_l"), ual().findBone("foot_r") };
    ASSERT_GE(foot[0], 0);
    ASSERT_GE(foot[1], 0);
    const std::vector<glm::mat4> still = rig.bones(points, 0.4f);
    points.walk = 1.2f;
    float ahead = -1.0f, behind = 1.0f; // left foot's lead over the right, along the walk (model z)
    for (int i = 0; i < 24; ++i) {
        const float t = 0.05f * float(i);
        const std::vector<glm::mat4> w = rig.bones(points, t);
        const float lead = pos(w, foot[0]).z - pos(w, foot[1]).z;
        ahead = std::max(ahead, lead);
        behind = std::min(behind, lead);
        for (int s = 0; s < 2; ++s) {
            const khy::HandRig h = khy::makeHandRig(ual(), s == 0);
            const glm::vec3 grip = glm::vec3(inBody * glm::vec4(points.hand[s], 1.0f));
            const glm::vec3 palm = glm::vec3((w[static_cast<size_t>(h.hand)] * h.palm)[3]);
            EXPECT_LT(glm::length(palm - grip), 0.06f) << "side " << s << " at " << t << " s: the hand stays on its handle";
        }
        for (const khy::BodyClip& c : khy::findBodyClipping(body, w))
            ADD_FAILURE() << ual().bones[size_t(c.a)].name << " clips " << ual().bones[size_t(c.b)].name << " by " << c.share << " at " << t << " s";
    }
    EXPECT_GT(ahead - behind, 0.3f) << "the feet pass each other: a stride";
    points.walk = 0.0f;
    const std::vector<glm::mat4> again = rig.bones(points, 0.4f);
    EXPECT_NEAR(glm::length(pos(again, foot[0]) - pos(still, foot[0])), 0.0f, 1e-5f) << "0 m/s stands as before";
}

// Bending to low grips the knees bend and the feet stay where the clip stands them, flat (BUILD's PC check 2026-12-01:
// the back foot went 3 cm into the floor and tipped, reading as a leg bent with its foot off the floor).
TEST(RiderPose, TheFeetStayFlatOnTheFloorAsTheKneesBend) {
    NEED_UAL();
    std::map<std::string, khy::interact::Entry> all;
    std::string why;
    ASSERT_TRUE(khy::interact::fromJson(R"({"low": {"shapes": [{"name": "stand", "kind": "use", "pos": [0, 0, 0]},
        {"name": "hand_l", "kind": "grab", "pos": [0.27, 0.55, 0.35], "rot": [0, 90, 90]},
        {"name": "hand_r", "kind": "grab", "pos": [-0.27, 0.55, 0.35], "rot": [0, -90, 90]}]},
        "none": {"shapes": [{"name": "stand", "kind": "use", "pos": [0, 0, 0]}]}})",
                                        all, &why))
        << why;
    const khy::RiderRig rig(ual(), "", true);
    const khy::VehicleRiderPoints standing = khy::riderPoints(glm::mat4(1.0f), &all["none"], {});
    const std::vector<glm::mat4> stand = rig.bones(standing);
    const std::vector<glm::mat4> rest = khy::poseToModel(ual(), khy::AnimationSet(ual()).restPose());
    for (const float height : { 0.4f, 0.55f, 0.7f }) {
        for (khy::interact::Shape& s : all["low"].shapes)
            if (s.name != "stand") s.position.y = height;
        const khy::VehicleRiderPoints low = khy::riderPoints(glm::mat4(1.0f), &all["low"], {});
        const std::vector<glm::mat4> bent = rig.bones(low);
        // The ankles stay where the clip stands them (flat on the floor), the heels down: each foot and its ball at
        // their rest height (BUILD's PC check: the back foot stood on its toes).
        for (const char* name : { "foot_l", "foot_r" }) {
            const int b = ual().findBone(name);
            if (b < 0) continue;
            const glm::vec3 d = pos(bent, b) - pos(stand, b);
            EXPECT_LT(glm::length(glm::vec2(d.x, d.z)), 0.01f) << name << " at grips " << height << " m";
        }
        for (const char* name : { "foot_l", "foot_r", "ball_l", "ball_r" }) {
            const int b = ual().findBone(name);
            if (b < 0) continue;
            EXPECT_NEAR(pos(bent, b).y, pos(rest, b).y, 0.015f) << name << " at grips " << height << " m";
        }
    }
}

// Low grips in front: the back leans first and the knees bend only for what it cannot reach (BUILD's PC check: grips at
// 0.55 m walked a barrow in a deep squat).
TEST(RiderPose, LowGripsLeanTheBackBeforeTheKneesBend) {
    NEED_UAL();
    std::map<std::string, khy::interact::Entry> all;
    std::string why;
    ASSERT_TRUE(khy::interact::fromJson(R"({"low": {"shapes": [{"name": "stand", "kind": "use", "pos": [0, 0, 0]},
        {"name": "hand_l", "kind": "grab", "pos": [0.27, 0.55, 0.45], "rot": [0, 90, 90]},
        {"name": "hand_r", "kind": "grab", "pos": [-0.27, 0.55, 0.45], "rot": [0, -90, 90]}]},
        "none": {"shapes": [{"name": "stand", "kind": "use", "pos": [0, 0, 0]}]}})",
                                        all, &why))
        << why;
    const khy::RiderRig rig(ual(), "", true);
    const std::vector<glm::mat4> stand = rig.bones(khy::riderPoints(glm::mat4(1.0f), &all["none"], {}));
    khy::VehicleRiderPoints low = khy::riderPoints(glm::mat4(1.0f), &all["low"], {});
    const int pelvis = ual().findBone("pelvis");
    ASSERT_GE(pelvis, 0);
    for (const float walk : { 0.0f, 1.2f }) {
        low.walk = walk;
        for (const float time : { 0.0f, 0.3f, 0.6f }) {
            const std::vector<glm::mat4> bent = rig.bones(low, time);
            const float drop = pos(stand, pelvis).y - pos(bent, pelvis).y;
            EXPECT_LT(drop, 0.2f) << "hips " << drop << " m down, walking " << walk << " at " << time << " s";
            for (const char* hand : { "hand_l", "hand_r" }) {
                const int b = ual().findBone(hand);
                ASSERT_GE(b, 0);
                const glm::vec3 at = glm::vec3(rig.place(low) * glm::vec4(pos(bent, b), 1.0f));
                EXPECT_LT(glm::length(at - glm::vec3(hand[5] == 'l' ? 0.27f : -0.27f, 0.55f, 0.45f)), 0.12f) << hand;
            }
        }
    }
}

// BUILD's PC check (2026-12-01): a body sitting on a chest, its hands moved from low on the chest's front to high,
// went straight up through its own thighs. The in-betweens take the hands round the body at both key poses, so the
// move clips nothing the poses don't (the low pose's own forearm-in-thigh stays the pose's to fix).
TEST(RiderPose, InBetweensOnAChestGoRoundTheThighs) {
    NEED_UAL();
    std::map<std::string, khy::interact::Entry> all;
    std::string why;
    ASSERT_TRUE(khy::interact::fromJson(R"({"chest": {"shapes": [
        {"name": "front", "kind": "use", "pos": [0, 0.9, 0.85], "rot": [0, 180, 0], "half": [0.5, 0.9, 0.3]},
        {"name": "hand_l", "kind": "grab", "pos": [0.1826, 1.2698, 0.3401], "half": [0.02, 0.06, 0.02], "hand": "power"},
        {"name": "hand_r", "kind": "grab", "pos": [-0.1766, 1.2696, 0.3425], "half": [0.02, 0.06, 0.02], "hand": "power"}],
      "poses": [
        {"name": "low", "shapes": [
          {"name": "hand_l", "kind": "grab", "pos": [0.1826, 0.3751, 0.3401], "half": [0.02, 0.06, 0.02], "hand": "power"},
          {"name": "hand_r", "kind": "grab", "pos": [-0.1766, 0.3545, 0.3425], "half": [0.02, 0.06, 0.02], "hand": "power"}]},
        {"name": "high", "shapes": [
          {"name": "hand_l", "kind": "grab", "pos": [0.1826, 1.2698, 0.3401], "half": [0.02, 0.06, 0.02], "hand": "power"},
          {"name": "hand_r", "kind": "grab", "pos": [-0.1766, 1.2696, 0.3425], "half": [0.02, 0.06, 0.02], "hand": "power"}]}]}})",
                                        all, &why))
        << why;
    const khy::interact::Entry& chest = all["chest"];
    const khy::interact::KeyPose* low = chest.keyPose("low");
    const khy::interact::KeyPose* high = chest.keyPose("high");
    ASSERT_TRUE(low && high);
    const khy::RiderRig rig(ual(), "", false);
    int straightFrames = 0, roundFrames = 0;
    // The lid's height is the model's own (the editor sits a body on top of a thing without a seat): BUILD's real chest
    // differs from a hand-written one, so every height from a low box to a tall one.
    for (const float lid : { 0.4f, 0.6f, 0.8f, 1.0f })
    for (const float back : { -0.2f, -0.1f, 0.0f, 0.1f, 0.2f }) {
    SCOPED_TRACE("lid " + khy::floatText(double(lid)) + " back " + khy::floatText(double(back)));
    const glm::vec3 top(0.0f, lid, back);
    const khy::BodyCapsules caps = khy::measureBodyCapsules(ual());
    ASSERT_GT(caps.size(), 0u);
    const auto pointsAt = [&](const khy::interact::KeyPose& k) {
        khy::interact::Entry e = chest;
        e.applyPose(k);
        return khy::riderPoints(glm::mat4(1.0f), &e, {}, top);
    };
    const khy::interact::HandDetours plan = rig.planBetween(*low, *high, pointsAt);
    const auto pairOf = [](const khy::BodyClip& c) { return std::make_pair(std::min(c.a, c.b), std::max(c.a, c.b)); };
    std::map<std::pair<int, int>, float> poses;
    for (const khy::interact::KeyPose* k : { low, high })
        for (const khy::BodyClip& c : khy::findBodyClipping(caps, rig.bones(pointsAt(*k))))
            poses[pairOf(c)] = std::max(poses[pairOf(c)], c.depth);
    for (const bool round : { false, true }) {
        int frames = 0;
        float deepest = 0.0f;
        std::string where;
        for (int i = 0; i <= 60; ++i) {
            const float t = float(i) / 60.0f;
            const khy::interact::KeyPose k = round ? khy::interact::inBetween(*low, *high, t, plan) : khy::interact::inBetween(*low, *high, t);
            bool clips = false;
            for (const khy::BodyClip& c : khy::findBodyClipping(caps, rig.bones(pointsAt(k)))) {
                const auto p = poses.find(pairOf(c));
                if (p != poses.end() && c.depth <= p->second + 0.005f) continue;
                clips = true;
                if (c.depth > deepest) { deepest = c.depth; where = ual().bones[size_t(c.a)].name + " in " + ual().bones[size_t(c.b)].name + " at " + khy::floatText(double(t)); }
            }
            frames += clips ? 1 : 0;
        }
        // The hands start 10 cm in the thighs in the low pose here (the pose's own clip): leaving them, the arm's solve
        // may still put a forearm a few millimetres deeper for a frame or two.
        if (round) {
            EXPECT_LE(frames, 3) << "deepest " << deepest * 1000.0f << " mm, " << where;
            roundFrames += frames;
        } else {
            straightFrames += frames;
        }
    }
    }
    // BUILD's PC check (35 of 245 frames clipped): across every chest, the planned paths clip in at most a tenth of the
    // frames the straight ones do.
    EXPECT_GT(straightFrames, 50);
    EXPECT_LE(roundFrames * 10, straightFrames);
}

// The Animation Studio keeps only the bones and clips of its body (the meshes are let go), so a rig made from that has no
// capsules of its own and planned nothing: BUILD's PC kept 36 of 248 frames clipped (2026-12-01). It is given the clip
// report's capsules, measured before the meshes went.
TEST(RiderPose, ARigWithoutMeshesPlansWithTheCapsulesItIsGiven) {
    NEED_UAL();
    std::map<std::string, khy::interact::Entry> all;
    std::string why;
    ASSERT_TRUE(khy::interact::fromJson(R"({"chest": {"shapes": [
        {"name": "hand_l", "kind": "grab", "pos": [0.1826, 1.2698, 0.3401], "half": [0.02, 0.06, 0.02], "hand": "power"},
        {"name": "hand_r", "kind": "grab", "pos": [-0.1766, 1.2696, 0.3425], "half": [0.02, 0.06, 0.02], "hand": "power"}],
      "poses": [
        {"name": "low", "shapes": [
          {"name": "hand_l", "kind": "grab", "pos": [0.1826, 0.3751, 0.3401], "half": [0.02, 0.06, 0.02], "hand": "power"},
          {"name": "hand_r", "kind": "grab", "pos": [-0.1766, 0.3545, 0.3425], "half": [0.02, 0.06, 0.02], "hand": "power"}]},
        {"name": "high", "shapes": [
          {"name": "hand_l", "kind": "grab", "pos": [0.1826, 1.2698, 0.3401], "half": [0.02, 0.06, 0.02], "hand": "power"},
          {"name": "hand_r", "kind": "grab", "pos": [-0.1766, 1.2696, 0.3425], "half": [0.02, 0.06, 0.02], "hand": "power"}]}]}})",
                                        all, &why))
        << why;
    const khy::interact::Entry& chest = all["chest"];
    const khy::BodyCapsules caps = khy::measureBodyCapsules(ual());
    khy::ModelData bare = ual();
    bare.meshes.clear(); // as the Studio keeps its body
    khy::RiderRig rig(bare, "", false);
    EXPECT_FALSE(rig.hasBodyCapsules());
    const glm::vec3 top(0.0f, 0.6f, -0.2f); // BUILD's case: 115 mm hand_l in thigh_l
    const auto pointsAt = [&](const khy::interact::KeyPose& k) {
        khy::interact::Entry e = chest;
        e.applyPose(k);
        return khy::riderPoints(glm::mat4(1.0f), &e, {}, top);
    };
    const khy::interact::HandDetours none = rig.planBetween(*chest.keyPose("low"), *chest.keyPose("high"), pointsAt);
    EXPECT_FALSE(none.hand[0].on || none.hand[1].on) << "no capsules, nothing to plan against";
    rig.setBodyCapsules(caps);
    const khy::interact::HandDetours plan = rig.planBetween(*chest.keyPose("low"), *chest.keyPose("high"), pointsAt);
    EXPECT_TRUE(plan.hand[0].on) << "the left hand goes round the left thigh";
}
