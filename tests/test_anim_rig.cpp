#include "khy/HoldInHand.h"
#include "khy/Interactions.h"
#include "khy/AnimRig.h"
#include "khy/JumpArms.h"
#include "khy/Steps.h"
#include "khy/Animator.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <filesystem>
#include <map>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <system_error>
#include <tuple>
#include <utility>
#include <vector>

using khy::ModelData;
using khy::Pose;

namespace {

khy::ModelBone bone(const char* name, int parent, const glm::mat4& local) {
    khy::ModelBone b;
    b.name = name;
    b.parent = parent;
    b.localRest = local;
    return b;
}

glm::mat4 at(float x, float y, float z) { return glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z)); }

// A pair of legs hanging from a pelvis 0.9 m up: thigh 0.45, calf 0.45,
// feet on the floor (y = 0), 0.1 m either side.
ModelData legs() {
    ModelData m;
    m.bones.push_back(bone("Root", -1, glm::mat4(1.0f)));
    m.bones.push_back(bone("Pelvis", 0, at(0, 0.9f, 0)));
    for (float side : { -0.1f, 0.1f }) {
        const bool left = side < 0;
        const int thigh = static_cast<int>(m.bones.size());
        m.bones.push_back(bone(left ? "Thigh_L" : "Thigh_R", 1, at(side, 0, 0)));
        m.bones.push_back(bone(left ? "calf_l" : "calf_r", thigh, at(0, -0.45f, 0)));
        m.bones.push_back(bone(left ? "Foot_L" : "Foot_R", thigh + 1, at(0, -0.45f, 0)));
    }
    return m;
}

// A chest 1.4 m up with both arms straight out (a T-pose), facing +Z (the
// left arm at +X): upper arm 0.3, forearm 0.25.
ModelData arms() {
    ModelData m;
    m.bones.push_back(bone("Root", -1, glm::mat4(1.0f)));
    m.bones.push_back(bone("Spine_03", 0, at(0, 1.4f, 0)));
    for (float side : { 1.0f, -1.0f }) {
        const bool left = side > 0;
        const int upper = static_cast<int>(m.bones.size());
        m.bones.push_back(bone(left ? "upperarm_l" : "upperarm_r", 1, at(0.2f * side, 0, 0)));
        m.bones.push_back(bone(left ? "lowerarm_l" : "lowerarm_r", upper, at(0.3f * side, 0, 0)));
        m.bones.push_back(bone(left ? "hand_l" : "hand_r", upper + 1, at(0.25f * side, 0, 0)));
    }
    return m;
}

Pose restPose(const ModelData& m) { return khy::AnimationSet(m).restPose(); }

glm::vec3 pos(const ModelData& m, const Pose& p, int b) { return glm::vec3(khy::poseToModel(m, p)[static_cast<size_t>(b)][3]); }

} // namespace

TEST(AnimRig, TwoBoneReachesTheTarget) {
    ModelData m = legs();
    Pose p = restPose(m);
    const khy::TwoBoneChain leg = khy::findChain(m, "thigh_l", "calf_l", "foot_l");
    ASSERT_TRUE(leg.valid());
    // Foot up 0.3 and forward 0.2; the knee should go forward.
    const glm::vec3 target(-0.1f, 0.3f, 0.2f);
    khy::solveTwoBone(m, p, leg, target, glm::vec3(-0.1f, 0.5f, 1.0f));
    EXPECT_LT(glm::length(pos(m, p, leg.end) - target), 0.005f);
    EXPECT_GT(pos(m, p, leg.lower).z, 0.1f);
    // Bone lengths don't change.
    EXPECT_NEAR(glm::length(pos(m, p, leg.lower) - pos(m, p, leg.upper)), 0.45f, 1e-3f);
    EXPECT_NEAR(glm::length(pos(m, p, leg.end) - pos(m, p, leg.lower)), 0.45f, 1e-3f);
}

TEST(AnimRig, UnreachableTargetStraightensTowardIt) {
    ModelData m = legs();
    Pose p = restPose(m);
    const khy::TwoBoneChain leg = khy::findChain(m, "thigh_l", "calf_l", "foot_l");
    khy::solveTwoBone(m, p, leg, glm::vec3(-0.1f, 0.9f, -3.0f), glm::vec3(-0.1f, 0.5f, 1.0f));
    const glm::vec3 hip = pos(m, p, leg.upper), foot = pos(m, p, leg.end);
    EXPECT_NEAR(glm::length(foot - hip), 0.9f, 0.01f);
    EXPECT_LT(foot.z, -0.85f);
}

TEST(AnimRig, HalfWeightGoesHalfway) {
    ModelData m = legs();
    Pose p = restPose(m);
    const khy::TwoBoneChain leg = khy::findChain(m, "thigh_l", "calf_l", "foot_l");
    khy::solveTwoBone(m, p, leg, glm::vec3(-0.1f, 0.2f, 0.0f), glm::vec3(-0.1f, 0.5f, 1.0f), 0.5f);
    EXPECT_NEAR(pos(m, p, leg.end).y, 0.1f, 0.005f);
}

TEST(AnimRig, FeetFindUnevenGround) {
    ModelData m = legs();
    const khy::TwoBoneChain l = khy::findChain(m, "thigh_l", "calf_l", "foot_l");
    const khy::TwoBoneChain r = khy::findChain(m, "thigh_r", "calf_r", "foot_r");
    khy::FootPlacer placer(m, l, r, 1);
    // Left foot over a 0.2 m step, right foot over a 0.15 m dip.
    auto ground = [](const glm::vec3& from, glm::vec3& hit) {
        hit = glm::vec3(from.x, from.x < 0.0f ? 0.2f : -0.15f, from.z);
        return true;
    };
    Pose p;
    for (int i = 0; i < 120; ++i) { // settles over a couple of seconds' frames
        p = restPose(m);
        placer.apply(m, p, ground, 1.0f / 60.0f);
    }
    EXPECT_NEAR(pos(m, p, l.end).y, 0.2f, 0.01f);
    EXPECT_NEAR(pos(m, p, r.end).y, -0.15f, 0.01f);
    EXPECT_NEAR(placer.pelvisOffset(), -0.15f, 0.01f); // hips drop for the low foot
    // Off (in the air): back to the animated pose.
    for (int i = 0; i < 120; ++i) {
        p = restPose(m);
        placer.apply(m, p, ground, 1.0f / 60.0f, 0.0f);
    }
    EXPECT_NEAR(pos(m, p, l.end).y, 0.0f, 0.01f);
}

// The hips go down by `weight` of the drop: CharacterIk hands the placer 1 - the stair gait's
// weight on stairs, which only nears 0, and the full drop left a body standing on stairs squatting
// 29 cm low (Kees 2026-11-29).
TEST(AnimRig, FeetWeightScalesTheHipsDrop) {
    ModelData m = legs();
    const khy::TwoBoneChain l = khy::findChain(m, "thigh_l", "calf_l", "foot_l");
    const khy::TwoBoneChain r = khy::findChain(m, "thigh_r", "calf_r", "foot_r");
    auto ground = [](const glm::vec3& from, glm::vec3& hit) {
        hit = glm::vec3(from.x, from.x < 0.0f ? 0.2f : -0.15f, from.z);
        return true;
    };
    for (float weight : { 1.0f, 0.5f, 1e-5f }) {
        khy::FootPlacer placer(m, l, r, 1);
        Pose p;
        for (int i = 0; i < 120; ++i) {
            p = restPose(m);
            placer.apply(m, p, ground, 1.0f / 60.0f, weight);
        }
        const float hipsDown = pos(m, restPose(m), l.upper).y - pos(m, p, l.upper).y;
        EXPECT_NEAR(hipsDown, 0.15f * weight, 0.01f) << "weight " << weight;
    }
}

// On a 20 degree slope the feet turn with it (model space: the rotation
// from the animated foot to the placed one takes up onto the normal);
// a 50 degree one is clamped to maxTilt.
TEST(AnimRig, FeetTiltWithTheSlope) {
    ModelData m = legs();
    const khy::TwoBoneChain l = khy::findChain(m, "thigh_l", "calf_l", "foot_l");
    const khy::TwoBoneChain r = khy::findChain(m, "thigh_r", "calf_r", "foot_r");
    for (float slope : { 20.0f, 50.0f }) {
        khy::FootPlacer placer(m, l, r, 1);
        const glm::vec3 n = glm::angleAxis(glm::radians(slope), glm::vec3(1, 0, 0)) * glm::vec3(0, 1, 0);
        auto ground = [&](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
            hit = glm::vec3(from.x, 0.0f, from.z);
            normal = n;
            return true;
        };
        Pose p;
        for (int i = 0; i < 120; ++i) {
            p = restPose(m);
            placer.apply(m, p, khy::FootPlacer::SurfaceQuery(ground), 1.0f / 60.0f);
        }
        const std::vector<glm::mat4> before = khy::poseToModel(m, restPose(m));
        const std::vector<glm::mat4> after = khy::poseToModel(m, p);
        const glm::quat delta = glm::quat_cast(glm::mat3(after[static_cast<size_t>(l.end)])) * glm::inverse(glm::quat_cast(glm::mat3(before[static_cast<size_t>(l.end)])));
        const glm::vec3 footUp = delta * glm::vec3(0, 1, 0);
        const float expected = std::min(slope, 30.0f);
        EXPECT_NEAR(glm::degrees(std::acos(glm::clamp(footUp.y, -1.0f, 1.0f))), expected, 1.0f) << "slope " << slope;
        EXPECT_GT(footUp.z, 0.0f); // tilted the same way as the ground
        EXPECT_NEAR(pos(m, p, l.end).y, 0.0f, 0.01f); // still standing on it
    }
}

// Feet with a ball bone, ankles 0.08 m up: a foot whose heel is over the
// floor and whose toes are over a 0.2 m step stands on the step, at once
// (a planted foot never sinks in while the smoothing catches up).
TEST(AnimRig, FootHalfOverAStepStandsOnIt) {
    ModelData m;
    m.bones.push_back(bone("Root", -1, glm::mat4(1.0f)));
    m.bones.push_back(bone("Pelvis", 0, at(0, 0.98f, 0)));
    for (float side : { -0.1f, 0.1f }) {
        const bool left = side < 0;
        const int thigh = static_cast<int>(m.bones.size());
        m.bones.push_back(bone(left ? "Thigh_L" : "Thigh_R", 1, at(side, 0, 0)));
        m.bones.push_back(bone(left ? "calf_l" : "calf_r", thigh, at(0, -0.45f, 0)));
        m.bones.push_back(bone(left ? "Foot_L" : "Foot_R", thigh + 1, at(0, -0.45f, 0)));
        m.bones.push_back(bone(left ? "ball_l" : "ball_r", thigh + 2, at(0, -0.06f, 0.14f)));
    }
    const khy::TwoBoneChain l = khy::findChain(m, "thigh_l", "calf_l", "foot_l");
    const khy::TwoBoneChain r = khy::findChain(m, "thigh_r", "calf_r", "foot_r");
    khy::FootPlacer placer(m, l, r, 1);
    // The step starts 0.1 m in front of the ankles, under the left foot only.
    auto ground = [](const glm::vec3& from, glm::vec3& hit) {
        hit = glm::vec3(from.x, from.x < 0.0f && from.z > 0.1f ? 0.2f : 0.0f, from.z);
        return true;
    };
    Pose p = restPose(m);
    placer.apply(m, p, ground, 1.0f / 60.0f); // one frame
    const int ballL = 5;
    EXPECT_GE(pos(m, p, ballL).y, 0.2f - 0.005f);              // the toes are on the step, not in it
    EXPECT_NEAR(pos(m, p, r.end).y, 0.08f, 0.01f);             // the other foot stays on the floor
}

// Task 121b: a foot in the air over a much higher floor (the step behind
// it, walking down stairs) is not pulled up to the hip, where the knee
// folds flat and its side flips from frame to frame: it clears the floor
// by a little, not by its whole swing, and stays at least minReach of the
// leg from the hip. The old settings show what it did.
TEST(AnimRig, ASwingingFootOverAHighStepKeepsItsReach) {
    ModelData m = legs();
    const khy::TwoBoneChain l = khy::findChain(m, "thigh_l", "calf_l", "foot_l");
    const khy::TwoBoneChain r = khy::findChain(m, "thigh_r", "calf_r", "foot_r");
    auto ground = [](const glm::vec3& from, glm::vec3& hit) {
        hit = glm::vec3(from.x, from.x < 0.0f ? 0.45f : 0.0f, from.z);
        return true;
    };
    auto run = [&](const khy::FootPlacer::Settings& s) {
        khy::FootPlacer placer(m, l, r, 1, s);
        Pose p;
        for (int i = 0; i < 60; ++i) {
            p = restPose(m);
            // The clip swings the left foot 0.25 m up and a little forward.
            khy::solveTwoBone(m, p, l, glm::vec3(-0.1f, 0.25f, 0.1f), glm::vec3(-0.1f, 0.5f, 1.0f));
            placer.apply(m, p, ground, 1.0f / 60.0f);
        }
        return std::make_pair(glm::length(pos(m, p, l.end) - pos(m, p, l.upper)), pos(m, p, r.end).y);
    };
    const khy::FootPlacer::Settings now;
    const auto [reach, rightY] = run(now);
    EXPECT_GE(reach, now.minReach * 0.9f - 0.01f); // half the leg (0.45 m) at least
    EXPECT_NEAR(rightY, 0.0f, 0.01f);              // the planted foot stays on its floor
    khy::FootPlacer::Settings old;
    old.swingClearance = -1.0f;
    old.minReach = 0.0f;
    EXPECT_LT(run(old).first, 0.3f); // before: folded up under the hip
}

// Task 122h (Kees: "you see the character shaking a lot" on the stairs): a foot with the clip's
// sole still down whose floor comes up a whole riser at once (a swing starting with the toes on the
// floor, slid over the next stair's edge) rises eased, at the swing's speed, instead of in one frame
// (16 cm, the knee 61 degrees in a frame, once a step). It still gets there.
TEST(AnimRig, AFloorComingUpARiserAtOnceIsClimbedEased) {
    ModelData m = legs();
    const khy::TwoBoneChain l = khy::findChain(m, "thigh_l", "calf_l", "foot_l");
    const khy::TwoBoneChain r = khy::findChain(m, "thigh_r", "calf_r", "foot_r");
    int frame = 0;
    auto ground = [&frame](const glm::vec3& from, glm::vec3& hit) {
        hit = glm::vec3(from.x, from.x < 0.0f && frame >= 10 ? 0.2f : 0.0f, from.z);
        return true;
    };
    auto run = [&](const khy::FootPlacer::Settings& s, float* firstRise, float* end) {
        khy::FootPlacer placer(m, l, r, 1, s);
        float before = 0.0f;
        *firstRise = 0.0f;
        for (frame = 0; frame < 60; ++frame) {
            Pose p = restPose(m);
            // The clip's foot a little forward and bent, its sole on the floor.
            khy::solveTwoBone(m, p, l, glm::vec3(-0.1f, 0.0f, 0.15f), glm::vec3(-0.1f, 0.5f, 1.0f));
            placer.apply(m, p, ground, 1.0f / 60.0f);
            const float y = pos(m, p, l.end).y;
            if (frame == 10) *firstRise = y - before;
            before = y;
            *end = y;
        }
    };
    float first = 0.0f, end = 0.0f;
    const khy::FootPlacer::Settings now;
    run(now, &first, &end);
    EXPECT_LT(first, 0.03f);         // the first frame: a little (at once it was the whole 0.2 m)
    EXPECT_GT(end, 0.19f);           // and it gets onto the step
    khy::FootPlacer::Settings old;
    old.stepUpAtOnce = 10.0f;        // the 122g rule: a sole that is down goes up at once
    run(old, &first, &end);
    EXPECT_GT(first, 0.1f);
}

// Kees 2026-12-07 ("when he plants the step, he kind of jerks into the spot", watched at 15-19 fps): a foot in the air over a
// tread that is 0.2 m lower than the one it left comes down on a spring that speeds up and slows down (swingDropHalfLife),
// the same path at 15 fps as at 60. Followed at riseSmoothing it went at full speed at once: 10 cm in the first 60 fps frame,
// nearly all 20 cm in the first 15 fps one.
TEST(AnimRig, AFootInTheAirComesDownToALowerTreadEasedAtAnyFrameRate) {
    ModelData m = legs();
    const khy::TwoBoneChain l = khy::findChain(m, "thigh_l", "calf_l", "foot_l");
    const khy::TwoBoneChain r = khy::findChain(m, "thigh_r", "calf_r", "foot_r");
    constexpr float kDrop = 0.2f, kFrom = 0.2f; // m, s
    struct Run {
        std::vector<float> y; // the left ankle after each frame
        float worstFrameDrop = 0.0f;
    };
    auto run = [&](const khy::FootPlacer::Settings& s, int fps) {
        khy::FootPlacer placer(m, l, r, 1, s);
        const float dt = 1.0f / static_cast<float>(fps);
        float t = 0.0f;
        auto ground = [&t](const glm::vec3& from, glm::vec3& hit) {
            hit = glm::vec3(from.x, from.x < 0.0f && t >= kFrom - 1e-4f ? -kDrop : 0.0f, from.z);
            return true;
        };
        Run out;
        for (int n = 0; n <= fps; ++n) {
            t = static_cast<float>(n) * dt;
            Pose p = restPose(m);
            // The clip swings the left foot 0.3 m up (its sole well off the floor) and holds it there.
            khy::solveTwoBone(m, p, l, glm::vec3(-0.1f, 0.3f, 0.1f), glm::vec3(-0.1f, 0.5f, 1.0f));
            placer.apply(m, p, ground, dt);
            out.y.push_back(pos(m, p, l.end).y);
            if (n > 0 && t >= kFrom - 1e-4f) out.worstFrameDrop = std::max(out.worstFrameDrop, out.y[size_t(n - 1)] - out.y[size_t(n)]);
        }
        return out;
    };
    const khy::FootPlacer::Settings now;
    const Run a = run(now, 60), b = run(now, 15);
    const float start = a.y[11];
    EXPECT_NEAR(a.y.back(), start - kDrop, 0.01f); // it gets down there
    EXPECT_LT(a.worstFrameDrop * 60.0f, 2.6f);    // never faster than ~2.5 m/s (a swing's speed)
    // The first frame over the lower tread moves it least: it speeds up.
    EXPECT_LT(a.y[11] - a.y[12], a.y[12] - a.y[13]);
    // The same path at 15 fps as at 60, timed from the frame before each first saw the lower tread (15 fps frame 2, 60 fps
    // frame 11): 15 fps frame k is 60 fps frame 4k + 3.
    for (int k = 3; k <= 6; ++k) EXPECT_NEAR(b.y[static_cast<size_t>(k)], a.y[static_cast<size_t>(4 * k + 3)], 0.01f) << k;
    khy::FootPlacer::Settings old;
    old.swingDropHalfLife = 0.0f; // at riseSmoothing, as before
    EXPECT_GT(run(old, 60).worstFrameDrop, 0.08f);
    EXPECT_GT(run(old, 15).worstFrameDrop, 0.18f);
}

// The shoulder girdle: overhead, the clavicle lifts (the shoulder rises);
// reaching low in front, it barely moves.
ModelData armsWithClavicles() {
    ModelData m;
    m.bones.push_back(bone("Root", -1, glm::mat4(1.0f)));
    m.bones.push_back(bone("Spine_03", 0, at(0, 1.4f, 0)));
    for (float side : { 1.0f, -1.0f }) {
        const bool left = side > 0;
        const int clav = static_cast<int>(m.bones.size());
        m.bones.push_back(bone(left ? "clavicle_l" : "clavicle_r", 1, at(0.04f * side, 0, 0)));
        m.bones.push_back(bone(left ? "upperarm_l" : "upperarm_r", clav, at(0.16f * side, 0, 0)));
        m.bones.push_back(bone(left ? "lowerarm_l" : "lowerarm_r", clav + 1, at(0.3f * side, 0, 0)));
        m.bones.push_back(bone(left ? "hand_l" : "hand_r", clav + 2, at(0.25f * side, 0, 0)));
    }
    return m;
}

TEST(AnimRig, HumanArmLiftsTheShoulderGirdleOverhead) {
    const ModelData m = armsWithClavicles();
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::TwoBoneChain l = khy::findChain(m, "upperarm_l", "lowerarm_l", "hand_l");
    const khy::HumanArm arm = khy::makeHumanArm(m, r, l);
    ASSERT_GE(arm.clavicle, 0);
    const float restShoulderY = pos(m, restPose(m), r.upper).y;

    Pose up = restPose(m);
    khy::ArmGoal overhead;
    overhead.hand = glm::vec3(-0.25f, 1.4f + 0.58f, 0.05f);
    khy::solveHumanArm(m, up, arm, overhead);
    EXPECT_GT(pos(m, up, r.upper).y, restShoulderY + 0.04f); // shrugged
    EXPECT_LT(glm::length(pos(m, up, r.end) - overhead.hand), 0.01f);

    Pose low = restPose(m);
    khy::ArmGoal front;
    front.hand = glm::vec3(-0.2f, 1.1f, 0.3f);
    khy::solveHumanArm(m, low, arm, front);
    EXPECT_LT(std::abs(pos(m, low, r.upper).y - restShoulderY), 0.015f);

    // Off: the shoulder stays where it is.
    khy::ArmLimits still;
    still.shoulderShrug = still.shoulderReach = 0.0f;
    Pose fixed = restPose(m);
    khy::solveHumanArm(m, fixed, arm, overhead, still);
    EXPECT_NEAR(pos(m, fixed, r.upper).y, restShoulderY, 1e-4f);
}

// The collarbone never points up past shoulderLiftMax, however far the girdle (or the clip) lifts it (CB hang, Kees
// 2026-12-15: the shoulders went into the head).
TEST(AnimRig, HumanArmShoulderLiftIsCapped) {
    const ModelData m = armsWithClavicles();
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::TwoBoneChain l = khy::findChain(m, "upperarm_l", "lowerarm_l", "hand_l");
    const khy::HumanArm arm = khy::makeHumanArm(m, r, l);
    ASSERT_GE(arm.clavicle, 0);
    khy::ArmGoal overhead;
    overhead.hand = glm::vec3(-0.25f, 1.4f + 0.58f, 0.05f);
    khy::ArmLimits big;
    big.shoulderShrug = 80.0f;
    big.shoulderLiftMax = 0.0f; // no cap: the collarbone goes up past 25 degrees
    Pose free = restPose(m);
    khy::solveHumanArm(m, free, arm, overhead, big);
    auto liftDeg = [&](const Pose& p) {
        const glm::vec3 d = pos(m, p, r.upper) - pos(m, p, arm.clavicle);
        return glm::degrees(std::asin(glm::clamp(d.y / glm::length(d), -1.0f, 1.0f)));
    };
    EXPECT_GT(liftDeg(free), 30.0f);
    big.shoulderLiftMax = 25.0f;
    Pose capped = restPose(m);
    khy::solveHumanArm(m, capped, arm, overhead, big);
    EXPECT_LT(liftDeg(capped), 25.5f);
    EXPECT_GT(liftDeg(capped), 20.0f);
}

// Straight up, the hand can't go far across behind the head (the range
// closes in overhead).
TEST(AnimRig, HumanArmRangeClosesInOverhead) {
    const ModelData m = arms();
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::TwoBoneChain l = khy::findChain(m, "upperarm_l", "lowerarm_l", "hand_l");
    const khy::HumanArm arm = khy::makeHumanArm(m, r, l);
    Pose p = restPose(m);
    khy::ArmGoal goal;
    goal.hand = glm::vec3(0.1f, 1.4f + 0.54f, -0.05f); // up, across to the left and behind the head
    const khy::ArmResult res = khy::solveHumanArm(m, p, arm, goal);
    EXPECT_TRUE(res.limited);
    const glm::vec3 d = pos(m, p, r.end) - pos(m, p, r.upper);
    // Measured from straight ahead toward the other side (+X here).
    const float across = glm::degrees(std::atan2(d.x, d.z));
    EXPECT_GT(across, 0.0f);
    EXPECT_LT(across, 45.0f); // at shoulder height it could go to 70
}

// Clips that walk away from their start (root motion baked in) play in
// place; the sway stays; a turn in place isn't touched.
TEST(AnimRig, ClipsThatTravelPlayInPlace) {
    ModelData m;
    m.bones.push_back(bone("Root", -1, glm::mat4(1.0f)));
    m.bones.push_back(bone("Hips", 0, at(0, 0.5f, 0)));
    m.bones.push_back(bone("Head", 1, at(0, 0, 0.4f)));
    khy::ModelAnimation walk;
    walk.name = "Walk";
    walk.duration = 1.0f;
    walk.sampleRate = 30.0f;
    khy::ModelAnimation turn = walk;
    turn.name = "Turn";
    for (int f = 0; f <= 30; ++f) {
        const float t = static_cast<float>(f) / 30.0f;
        const float sway = 0.03f * std::sin(t * 6.2831853f);
        walk.frames.push_back({ glm::mat4(1.0f), at(sway, 0.5f, 1.2f * t), at(0, 0, 0.4f) });
        turn.frames.push_back({ glm::mat4(1.0f), at(0, 0.5f, 0) * glm::rotate(glm::mat4(1.0f), 1.5f * t, glm::vec3(0, 1, 0)), at(0, 0, 0.4f) });
    }
    m.animations = { walk, turn };
    EXPECT_EQ(khy::makeClipsInPlace(m), 1);
    const auto& w = m.animations[0].frames;
    EXPECT_NEAR(w.back()[1][3].z, w.front()[1][3].z, 1e-4f);  // no travel
    EXPECT_NEAR(w[7][1][3].x, 0.03f * std::sin(7.0f / 30.0f * 6.2831853f), 1e-4f); // sway kept
    EXPECT_NEAR(w[15][1][3].y, 0.5f, 1e-4f);
    EXPECT_NEAR(m.animations[1].frames.back()[1][3].x, 0.0f, 1e-6f); // the turn untouched
}

// With the real pack (KHY_ASSETS_DIR or assets/synty): POLYGON Dogs' walk
// has its travel baked into the skeleton; loaded, no bone walks away.
TEST(AnimRig, SyntyDogWalkPlaysInPlaceIfInstalled) {
    namespace fs = std::filesystem;
    std::vector<fs::path> roots = { fs::path(KHY_SOURCE_DIR) / "assets/synty" };
    if (const char* dir = std::getenv("KHY_ASSETS_DIR")) roots.insert(roots.begin(), dir);
    fs::path clip;
    for (const fs::path& r : roots)
        if (fs::exists(r / "POLYGON_Dogs/FBX/Animations/Locomotion/_POLYGON_Dog_Locomotion_Walking.fbx"))
            clip = r / "POLYGON_Dogs/FBX/Animations/Locomotion/_POLYGON_Dog_Locomotion_Walking.fbx";
    if (clip.empty()) GTEST_SKIP() << "POLYGON Dogs not installed";
    khy::ModelLoadOptions o;
    o.allowNoMeshes = true;
    auto maxTravel = [](const ModelData& m) {
        const khy::ModelAnimation& a = m.animations.front();
        auto worldOf = [&](const std::vector<glm::mat4>& locals) {
            std::vector<glm::mat4> w(m.bones.size());
            for (size_t b = 0; b < m.bones.size(); ++b) w[b] = m.bones[b].parent >= 0 ? w[static_cast<size_t>(m.bones[b].parent)] * locals[b] : locals[b];
            return w;
        };
        const auto first = worldOf(a.frames.front()), last = worldOf(a.frames.back());
        float most = 0.0f;
        for (size_t b = 0; b < m.bones.size(); ++b) {
            glm::vec3 d = glm::vec3(last[b][3]) - glm::vec3(first[b][3]);
            d.y = 0.0f;
            most = std::max(most, glm::length(d));
        }
        return most;
    };
    o.clipsInPlace = false;
    const ModelData raw = khy::loadModel(clip.string(), o);
    ASSERT_FALSE(raw.animations.empty());
    o.clipsInPlace = true;
    const ModelData inPlace = khy::loadModel(clip.string(), o);
    std::printf("dog walk: travels %.3f m as authored, %.3f m in place\n", static_cast<double>(maxTravel(raw)), static_cast<double>(maxTravel(inPlace)));
    EXPECT_LT(maxTravel(inPlace), 0.03f);
}

// Kevin Iglesias' Blender rigs (B- prefix, .L/.R sides) and the CMU mocap
// library's DAZ/Poser names, from the Unity store packs.
TEST(AnimRig, CanonicalNamesForBlenderAndDazRigs) {
    // Polytope Studio's characters: Mixamo's names behind "PT_".
    EXPECT_EQ(khy::canonicalBoneName("PT_Hips"), "pelvis");
    EXPECT_EQ(khy::canonicalBoneName("PT_LeftUpLeg"), "thigh_l");
    EXPECT_EQ(khy::canonicalBoneName("PT_RightForeArm"), "lowerarm_r");
    EXPECT_EQ(khy::canonicalBoneName("B-hips"), "pelvis");
    EXPECT_EQ(khy::canonicalBoneName("B-spine"), "spine_01");
    EXPECT_EQ(khy::canonicalBoneName("B-chest"), "spine_02");
    EXPECT_EQ(khy::canonicalBoneName("B-neck"), "neck_01");
    EXPECT_EQ(khy::canonicalBoneName("B-head"), "head");
    EXPECT_EQ(khy::canonicalBoneName("B-shoulder.L"), "clavicle_l");
    EXPECT_EQ(khy::canonicalBoneName("B-upperArm.R"), "upperarm_r");
    EXPECT_EQ(khy::canonicalBoneName("B-forearm.L"), "lowerarm_l");
    EXPECT_EQ(khy::canonicalBoneName("B-hand.R"), "hand_r");
    EXPECT_EQ(khy::canonicalBoneName("B-thigh.L"), "thigh_l");
    EXPECT_EQ(khy::canonicalBoneName("B-shin.R"), "calf_r");
    EXPECT_EQ(khy::canonicalBoneName("B-foot.L"), "foot_l");
    EXPECT_EQ(khy::canonicalBoneName("B-toe.R"), "ball_r");
    EXPECT_EQ(khy::canonicalBoneName("B-indexFinger02.L"), "index_02_l");
    EXPECT_EQ(khy::canonicalBoneName("B-pinky03.R"), "pinky_03_r");
    EXPECT_EQ(khy::canonicalBoneName("B-thumb01.L"), "thumb_01_l");
    EXPECT_EQ(khy::canonicalBoneName("B-handProp.L"), "handprop.l"); // not a body bone: kept
    EXPECT_EQ(khy::canonicalBoneName("hip"), "pelvis");
    EXPECT_EQ(khy::canonicalBoneName("abdomen"), "spine_01");
    EXPECT_EQ(khy::canonicalBoneName("chest"), "chest"); // other rigs use the word for other bones: alias it
    EXPECT_EQ(khy::canonicalBoneName("lCollar"), "clavicle_l");
    EXPECT_EQ(khy::canonicalBoneName("rShldr"), "upperarm_r");
    EXPECT_EQ(khy::canonicalBoneName("lForeArm"), "lowerarm_l");
    EXPECT_EQ(khy::canonicalBoneName("rHand"), "hand_r");
    EXPECT_EQ(khy::canonicalBoneName("lThigh"), "thigh_l");
    EXPECT_EQ(khy::canonicalBoneName("rShin"), "calf_r");
    EXPECT_EQ(khy::canonicalBoneName("lFoot"), "foot_l");
    EXPECT_EQ(khy::canonicalBoneName("rMid2"), "middle_02_r");
    EXPECT_EQ(khy::canonicalBoneName("lThumb1"), "thumb_01_l");
    EXPECT_EQ(khy::canonicalBoneName("rButtock"), "rbuttock"); // CMU's hip offset bone: no human bone
    // The names other rigs use keep their meaning.
    EXPECT_EQ(khy::canonicalBoneName("Hips"), "pelvis");
    EXPECT_EQ(khy::canonicalBoneName("Spine"), "spine");
    EXPECT_EQ(khy::canonicalBoneName("hand_l"), "hand_l");
    EXPECT_EQ(khy::canonicalBoneName("upperarm01.L"), "upperarm_l"); // MakeHuman
}

TEST(AnimRig, CanonicalNamesPairUalWithSynty) {
    EXPECT_EQ(khy::canonicalBoneName("UpperArm_L"), khy::canonicalBoneName("upperarm_l"));
    EXPECT_EQ(khy::canonicalBoneName("indexFinger_02_r"), khy::canonicalBoneName("index_02_r"));
    EXPECT_EQ(khy::canonicalBoneName("finger_01_l"), khy::canonicalBoneName("middle_01_l"));
    EXPECT_EQ(khy::canonicalBoneName("mixamorig:Hips"), "pelvis");
    // Mixamo's own names, as Vitruvian's rig has them: UAL's words for the same bones.
    for (const auto& [mixamo, ual] : std::vector<std::pair<const char*, const char*>>{
             { "mixamorig:Spine", "spine_01" },           { "mixamorig:Spine1", "spine_02" },         { "mixamorig:Spine2", "spine_03" },
             { "mixamorig:Neck", "neck_01" },             { "mixamorig:Head", "head" },               { "mixamorig:LeftShoulder", "clavicle_l" },
             { "mixamorig:LeftArm", "upperarm_l" },       { "mixamorig:RightForeArm", "lowerarm_r" }, { "mixamorig:LeftHand", "hand_l" },
             { "mixamorig:RightHandIndex2", "index_02_r" }, { "mixamorig:LeftHandThumb1", "thumb_01_l" }, { "mixamorig:LeftHandPinky3", "pinky_03_l" },
             { "mixamorig:LeftUpLeg", "thigh_l" },        { "mixamorig:RightLeg", "calf_r" },         { "mixamorig:LeftFoot", "foot_l" },
             { "mixamorig:RightToeBase", "ball_r" } })
        EXPECT_EQ(khy::canonicalBoneName(mixamo), ual) << mixamo;
    EXPECT_EQ(khy::canonicalBoneName("Spine"), "spine"); // only a Mixamo rig takes the table
    EXPECT_EQ(khy::canonicalBoneName("ball_leaf_l"), khy::canonicalBoneName("ball_l"));
    // Synty's older rig (Goblin War Camp): Shoulder is the upper arm, Elbow
    // the forearm, UpperLeg / LowerLeg / Ankle the leg, one Neck.
    EXPECT_EQ(khy::canonicalBoneName("Shoulder_L"), khy::canonicalBoneName("upperarm_l"));
    EXPECT_EQ(khy::canonicalBoneName("Elbow_R"), khy::canonicalBoneName("lowerarm_r"));
    EXPECT_EQ(khy::canonicalBoneName("UpperLeg_L"), khy::canonicalBoneName("thigh_l"));
    EXPECT_EQ(khy::canonicalBoneName("LowerLeg_R"), khy::canonicalBoneName("calf_r"));
    EXPECT_EQ(khy::canonicalBoneName("Ankle_L"), khy::canonicalBoneName("foot_l"));
    EXPECT_EQ(khy::canonicalBoneName("Neck"), khy::canonicalBoneName("neck_01"));
    EXPECT_EQ(khy::canonicalBoneName("Clavicle_L"), khy::canonicalBoneName("clavicle_l"));
}

// Target bones point along different axes than the source's, and the
// target is shorter: the retargeted swing must still move the leg
// forward, and the pelvis travel shrinks with the leg.
TEST(AnimRig, RetargetCopiesMotionNotAxes) {
    ModelData src = legs();
    ModelData tgt;
    tgt.bones.push_back(bone("root", -1, glm::mat4(1.0f)));
    tgt.bones.push_back(bone("pelvis", 0, at(0, 0.6f, 0)));
    tgt.bones.push_back(bone("thigh_l", 1, at(-0.08f, 0, 0) * glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0, 0, 1))));
    tgt.bones.push_back(bone("calf_l", 2, at(0.3f, 0, 0)));
    tgt.bones.push_back(bone("foot_l", 3, at(0.3f, 0, 0)));
    tgt.bones.push_back(bone("thigh_r", 1, at(0.08f, 0, 0))); // left at -X: faces -Z, like the source

    // Source clip: left thigh swings 45 degrees forward, pelvis moves up 0.09.
    khy::ModelAnimation clip;
    clip.name = "Kick";
    clip.duration = 0.0f;
    std::vector<glm::mat4> frame;
    frame.reserve(src.bones.size());
    for (const khy::ModelBone& b : src.bones) frame.push_back(b.localRest);
    frame[1] = at(0, 0.99f, 0);
    frame[2] = frame[2] * glm::rotate(glm::mat4(1.0f), glm::radians(-45.0f), glm::vec3(1, 0, 0));
    clip.frames.push_back(frame);
    src.animations.push_back(clip);

    khy::BoneMatch match = khy::matchBones(src, tgt);
    EXPECT_EQ(match.matched, 6);
    std::vector<khy::ModelAnimation> out = khy::retargetAnimations(src, tgt, match);
    ASSERT_EQ(out.size(), 1u);
    tgt.animations = out;
    khy::AnimationSet set(tgt);
    Pose p;
    set.sample(0, 0.0f, false, p);
    const glm::vec3 hip = pos(tgt, p, 2), foot = pos(tgt, p, 4);
    const glm::vec3 dir = glm::normalize(foot - hip);
    // 45 degrees forward and down, like the source.
    EXPECT_NEAR(dir.y, -std::sqrt(0.5f), 0.02f);
    EXPECT_NEAR(dir.z, std::sqrt(0.5f), 0.02f);
    // Pelvis: 0.09 up on a 0.9 m pelvis = 0.06 up on a 0.6 m one.
    EXPECT_NEAR(pos(tgt, p, 1).y, 0.66f, 0.005f);
}

// A pose a game made this frame (IK and all), copied onto another
// skeleton: the same as retargeting it as a clip, and a skeleton copied
// onto itself is left as it is.
TEST(AnimRig, PoseRetargetMatchesTheClipRetarget) {
    ModelData src = legs();
    std::vector<glm::mat4> frame;
    frame.reserve(src.bones.size());
    for (const khy::ModelBone& b : src.bones) frame.push_back(b.localRest);
    frame[2] = frame[2] * glm::rotate(glm::mat4(1.0f), glm::radians(-30.0f), glm::vec3(1, 0, 0));
    khy::ModelAnimation clip;
    clip.name = "Step";
    clip.frames.push_back(frame);
    src.animations.push_back(clip);

    ModelData tgt;
    tgt.bones.push_back(bone("root", -1, glm::mat4(1.0f)));
    tgt.bones.push_back(bone("pelvis", 0, at(0, 0.6f, 0)));
    tgt.bones.push_back(bone("thigh_l", 1, at(-0.08f, 0, 0) * glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0, 0, 1))));
    tgt.bones.push_back(bone("calf_l", 2, at(0.3f, 0, 0)));
    tgt.bones.push_back(bone("foot_l", 3, at(0.3f, 0, 0)));
    tgt.bones.push_back(bone("thigh_r", 1, at(0.08f, 0, 0)));
    const std::vector<khy::ModelAnimation> clips = khy::retargetAnimations(src, tgt, khy::matchBones(src, tgt));
    ASSERT_EQ(clips.size(), 1u);
    const khy::PoseRetarget retarget(src, tgt);
    ASSERT_TRUE(retarget.valid());
    std::vector<glm::mat4> locals;
    retarget.apply(frame, locals);
    ASSERT_EQ(locals.size(), tgt.bones.size());
    for (size_t b = 0; b < locals.size(); ++b)
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) EXPECT_NEAR(locals[b][c][r], clips[0].frames[0][b][c][r], 1e-5f) << b;

    const khy::PoseRetarget same(src, src);
    same.apply(frame, locals);
    for (size_t b = 0; b < locals.size(); ++b)
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) EXPECT_NEAR(locals[b][c][r], frame[b][c][r], 1e-4f) << b;
}

// ENG-G19 part 3: a character modelled in an A-pose (arms 45 degrees
// down) playing T-pose clips. Without rest matching it keeps the 45
// degrees in every frame; with it, the clip's rest is the target's.
namespace {

ModelData aPoseArms() {
    ModelData m = arms();
    for (khy::ModelBone& b : m.bones) {
        const std::string n = b.name;
        if (n == "upperarm_l") b.localRest = at(0.2f, 0, 0) * glm::rotate(glm::mat4(1.0f), glm::radians(-45.0f), glm::vec3(0, 0, 1));
        if (n == "upperarm_r") b.localRest = at(-0.2f, 0, 0) * glm::rotate(glm::mat4(1.0f), glm::radians(45.0f), glm::vec3(0, 0, 1));
    }
    return m;
}

// Model-space matrices from a retarget's locals.
std::vector<glm::mat4> chain(const ModelData& m, const std::vector<glm::mat4>& locals) {
    std::vector<glm::mat4> w(locals.size());
    for (size_t b = 0; b < locals.size(); ++b) w[b] = m.bones[b].parent >= 0 ? w[static_cast<size_t>(m.bones[b].parent)] * locals[b] : locals[b];
    return w;
}

glm::vec3 between(const std::vector<glm::mat4>& w, int from, int to) { return glm::normalize(glm::vec3(w[static_cast<size_t>(to)][3]) - glm::vec3(w[static_cast<size_t>(from)][3])); }

} // namespace

TEST(AnimRig, RestMatchingLiftsAnAPoseIntoTheClipsTPose) {
    const ModelData src = arms(), tgt = aPoseArms();
    std::vector<glm::mat4> rest;
    rest.reserve(src.bones.size());
    for (const khy::ModelBone& b : src.bones) rest.push_back(b.localRest);

    const khy::PoseRetarget off(src, tgt, khy::matchBones(src, tgt), false);
    std::vector<glm::mat4> locals;
    off.apply(rest, locals);
    glm::vec3 d = between(chain(tgt, locals), 2, 3); // left upper arm to elbow
    EXPECT_NEAR(d.y, -std::sqrt(0.5f), 1e-3f) << "without matching, the A-pose stays";
    EXPECT_FLOAT_EQ(off.restDifferenceDegrees(), 0.0f);

    const khy::PoseRetarget on(src, tgt);
    EXPECT_NEAR(on.restDifferenceDegrees(), 45.0f, 0.1f);
    on.apply(rest, locals);
    std::vector<glm::mat4> w = chain(tgt, locals);
    for (auto [upper, lower, hand, side] : { std::tuple{ 2, 3, 4, 1.0f }, std::tuple{ 5, 6, 7, -1.0f } }) {
        d = between(w, upper, lower);
        EXPECT_NEAR(d.x, side, 1e-3f);
        EXPECT_NEAR(d.y, 0.0f, 1e-3f);
        EXPECT_NEAR(glm::length(between(w, lower, hand) - glm::vec3(side, 0, 0)), 0.0f, 1e-3f);
        // The hand keeps its rest place on the forearm.
        const glm::quat handLocal = glm::quat_cast(glm::mat3(locals[static_cast<size_t>(hand)]));
        EXPECT_NEAR(std::abs(handLocal.w), 1.0f, 1e-4f);
    }
}

TEST(AnimRig, RestMatchingStillCopiesTheMotion) {
    const ModelData src = arms(), tgt = aPoseArms();
    std::vector<glm::mat4> frame;
    frame.reserve(src.bones.size());
    for (const khy::ModelBone& b : src.bones) frame.push_back(b.localRest);
    // The clip raises the left arm 30 degrees and bends the elbow 90 forward.
    frame[2] = frame[2] * glm::rotate(glm::mat4(1.0f), glm::radians(30.0f), glm::vec3(0, 0, 1));
    frame[3] = frame[3] * glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0, 1, 0));
    std::vector<glm::mat4> want;
    want.reserve(frame.size());
    for (size_t b = 0; b < frame.size(); ++b) want.push_back(src.bones[b].parent >= 0 ? want[static_cast<size_t>(src.bones[b].parent)] * frame[b] : frame[b]);

    const khy::PoseRetarget on(src, tgt);
    std::vector<glm::mat4> locals;
    on.apply(frame, locals);
    const std::vector<glm::mat4> w = chain(tgt, locals);
    EXPECT_LT(glm::length(between(w, 2, 3) - between(want, 2, 3)), 1e-3f) << "upper arm";
    EXPECT_LT(glm::length(between(w, 3, 4) - between(want, 3, 4)), 1e-3f) << "forearm";
}

TEST(AnimRig, SkeletonsRestingAlikeAreLeftAsTheyWere) {
    // UAL-like legs onto a target whose thigh axes differ but whose bones
    // point the same way: rest matching turns nothing.
    const ModelData src = legs();
    ModelData tgt;
    tgt.bones.push_back(bone("root", -1, glm::mat4(1.0f)));
    tgt.bones.push_back(bone("pelvis", 0, at(0, 0.6f, 0)));
    tgt.bones.push_back(bone("thigh_l", 1, at(-0.08f, 0, 0) * glm::rotate(glm::mat4(1.0f), glm::radians(-90.0f), glm::vec3(0, 0, 1))));
    tgt.bones.push_back(bone("calf_l", 2, at(0.3f, 0, 0)));
    tgt.bones.push_back(bone("foot_l", 3, at(0.3f, 0, 0)));
    tgt.bones.push_back(bone("thigh_r", 1, at(0.08f, 0, 0)));
    EXPECT_LT(khy::PoseRetarget(src, tgt).restDifferenceDegrees(), 0.01f);
    EXPECT_LT(khy::PoseRetarget(src, src).restDifferenceDegrees(), 0.01f);
}

// The benchmark: UAL's walk on one character of every installed Synty
// pack. How far each limb points from where the clip points it, with
// rest matching off and on (printed; the worst must drop under 2 degrees).
TEST(AnimRig, RestMatchingOnInstalledCharacters) {
    namespace fs = std::filesystem;
    const fs::path ual = fs::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
    const fs::path synty = fs::path(KHY_SOURCE_DIR) / "assets/synty";
    if (!fs::exists(ual) || !fs::exists(synty)) GTEST_SKIP() << "UAL or the Synty packs not installed";
    const ModelData src = khy::loadModel(ual.string());
    const khy::AnimationSet srcSet(src);
    const int walk = srcSet.find("Walk_Loop");
    ASSERT_GE(walk, 0);
    std::vector<fs::path> characters;
    for (const fs::directory_entry& pack : fs::directory_iterator(synty)) {
        std::vector<fs::path> found;
        std::error_code ec;
        for (auto it = fs::recursive_directory_iterator(pack.path(), fs::directory_options::follow_directory_symlink, ec);
             it != fs::recursive_directory_iterator(); it.increment(ec)) {
            const std::string name = it->path().filename().string();
            if (it->path().extension() == ".fbx" && (name.rfind("SK_Chr", 0) == 0 || name.rfind("SK_Character", 0) == 0)) found.push_back(it->path());
        }
        std::sort(found.begin(), found.end());
        if (!found.empty()) characters.push_back(found.front());
    }
    std::sort(characters.begin(), characters.end());
    if (characters.empty()) GTEST_SKIP() << "no Synty characters installed";
    const char* limbs[] = { "upperarm_l", "lowerarm_l", "upperarm_r", "lowerarm_r", "thigh_l", "calf_l", "thigh_r", "calf_r" };
    khy::ModelLoadOptions noAnims;
    noAnims.loadAnimations = false;
    float worstOff = 0.0f, worstOn = 0.0f, footMoved = 0.0f;
    for (const fs::path& path : characters) {
        const ModelData tgt = khy::loadModel(path.string(), noAnims);
        const khy::BoneMatch match = khy::matchBones(src, tgt);
        if (match.matched < 20) continue;
        // The source's facing turned onto the target's, as the retarget does.
        const glm::vec3 fs = khy::modelForward(src), ft = khy::modelForward(tgt);
        const glm::quat turn = glm::angleAxis(std::atan2(fs.z * ft.x - fs.x * ft.z, glm::dot(fs, ft)), glm::vec3(0, 1, 0));
        float errorOf[2] = {};
        std::map<std::pair<int, size_t>, glm::mat3> footOff; // (frame, bone) with matching off
        for (int on = 0; on < 2; ++on) {
            const khy::PoseRetarget retarget(src, tgt, match, on == 1);
            int frame = 0;
            for (const float t : khy::stepsBelow<float>(0.0f, srcSet.duration(walk), 0.1f)) {
                Pose p;
                srcSet.sample(walk, t, true, p);
                const std::vector<glm::mat4> want = khy::poseToModel(src, p);
                std::vector<glm::mat4> srcLocals, locals;
                khy::poseToLocals(p, srcLocals);
                retarget.apply(srcLocals, locals);
                const std::vector<glm::mat4> got = chain(tgt, locals);
                for (const char* limb : limbs) {
                    int t0 = -1;
                    for (size_t b = 0; b < tgt.bones.size(); ++b)
                        if (khy::canonicalBoneName(tgt.bones[b].name) == limb) t0 = static_cast<int>(b);
                    if (t0 < 0) continue;
                    const int s0 = match.sourceOf[static_cast<size_t>(t0)];
                    if (s0 < 0) continue;
                    int t1 = -1;
                    for (size_t b = 0; b < tgt.bones.size(); ++b)
                        if (tgt.bones[b].parent == t0 && match.sourceOf[b] >= 0) t1 = static_cast<int>(b);
                    if (t1 < 0) continue;
                    const int s1 = match.sourceOf[static_cast<size_t>(t1)];
                    const glm::vec3 a = turn * between(want, s0, s1), g = between(got, t0, t1);
                    errorOf[on] = std::max(errorOf[on], glm::degrees(std::acos(std::clamp(glm::dot(a, g), -1.0f, 1.0f))));
                }
                // Feet keep their own slope (flat on the floor at rest), matching or not.
                for (size_t b = 0; b < tgt.bones.size(); ++b) {
                    if (khy::canonicalBoneName(tgt.bones[b].name).rfind("foot", 0) != 0) continue;
                    // Each axis of the foot's frame, compared (the packs' bones carry scale, so no quaternions).
                    const glm::mat3 r(glm::normalize(glm::vec3(got[b][0])), glm::normalize(glm::vec3(got[b][1])), glm::normalize(glm::vec3(got[b][2])));
                    if (on == 0) {
                        footOff[{ frame, b }] = r;
                        continue;
                    }
                    for (int k = 0; k < 3; ++k) {
                        const float d = std::clamp(glm::dot(r[k], footOff[{ frame, b }][k]), -1.0f, 1.0f);
                        footMoved = std::max(footMoved, glm::degrees(std::acos(d)));
                    }
                }
                ++frame;
            }
        }
        std::printf("rest matching %-40s off %5.1f deg, on %5.1f deg (rest difference %.1f deg)\n", path.filename().string().c_str(),
                    static_cast<double>(errorOf[0]), static_cast<double>(errorOf[1]),
                    static_cast<double>(khy::PoseRetarget(src, tgt, match).restDifferenceDegrees()));
        worstOff = std::max(worstOff, errorOf[0]);
        worstOn = std::max(worstOn, errorOf[1]);
    }
    std::printf("rest matching, worst limb over %zu characters: off %.1f deg, on %.1f deg\n", characters.size(), static_cast<double>(worstOff),
                static_cast<double>(worstOn));
    std::printf("rest matching turned a foot by at most %.3f deg\n", static_cast<double>(footMoved));
    EXPECT_LT(worstOn, 2.0f);
    EXPECT_LT(footMoved, 0.1f); // float acos near 1
}

TEST(AnimRig, ModelForwardFromTheLegs) {
    ModelData m = legs(); // left leg at -X
    EXPECT_NEAR(khy::modelForward(m).z, -1.0f, 1e-4f);
    for (khy::ModelBone& b : m.bones) b.localRest[3].x = -b.localRest[3].x; // mirror: left at +X
    EXPECT_NEAR(khy::modelForward(m).z, 1.0f, 1e-4f);
}

TEST(AnimRig, RootMotionPlaysInPlaceAndReportsTravel) {
    ModelData m;
    m.bones.push_back(bone("root", -1, glm::mat4(1.0f)));
    khy::ModelAnimation walk;
    walk.name = "Walk";
    walk.duration = 1.0f;
    walk.sampleRate = 30.0f;
    for (int f = 0; f <= 30; ++f) walk.frames.push_back({ at(0, 0, 1.5f * static_cast<float>(f) / 30.0f) }); // 1.5 m per cycle
    m.animations.push_back(walk);
    khy::AnimationSet set(m);
    set.extractRootMotion(m, 0);
    Pose p;
    set.sample(0, 0.5f, true, p);
    EXPECT_NEAR(p[0].t.z, 0.0f, 1e-4f); // in place
    EXPECT_NEAR(set.rootTravel(0, 0.2f, 0.6f, true).z, 0.6f, 1e-3f);
    EXPECT_NEAR(set.rootTravel(0, 0.8f, 1.2f, true).z, 0.6f, 1e-3f); // across the loop

    khy::Animator anim(set);
    anim.play(anim.addClipState("walk", 0, true), 0.0f);
    float z = 0.0f;
    for (int i = 0; i < 60; ++i) {
        anim.update(1.0f / 60.0f);
        z += anim.rootMotion().z;
    }
    EXPECT_NEAR(z, 1.5f, 0.01f);
}

// With the real packs: UAL clips on a POLYGON Town character.
TEST(AnimRig, UalOnSyntyCharacterIfInstalled) {
    namespace fs = std::filesystem;
    const fs::path ual = fs::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
    const fs::path chr = fs::path(KHY_SOURCE_DIR) / "assets/synty/PolygonTown_Source_Files/Source_Files/Characters/SK_Character_Father_01.fbx";
    if (!fs::exists(ual) || !fs::exists(chr)) GTEST_SKIP() << "UAL or POLYGON Town not installed";
    ModelData src = khy::loadModel(ual.string());
    khy::ModelLoadOptions noAnims;
    noAnims.loadAnimations = false;
    ModelData tgt = khy::loadModel(chr.string(), noAnims);
    khy::BoneMatch match = khy::matchBones(src, tgt);
    // Everything but Synty's face bones pairs up.
    EXPECT_GE(match.matched, static_cast<int>(tgt.bones.size()) - 4);
    tgt.animations = khy::retargetAnimations(src, tgt, match);
    ASSERT_EQ(tgt.animations.size(), src.animations.size());
    khy::AnimationSet set(tgt);
    const int walk = set.find("Walk_Loop");
    ASSERT_GE(walk, 0);
    const khy::TwoBoneChain l = khy::findChain(tgt, "thigh_l", "calf_l", "foot_l");
    ASSERT_TRUE(l.valid());
    // Feet stay near the floor through the walk cycle.
    Pose p;
    float lowest = 1e9f, highest = -1e9f;
    for (const float t : khy::stepsBelow<float>(0.0f, set.duration(walk), 0.05f)) {
        set.sample(walk, t, true, p);
        const float y = pos(tgt, p, l.end).y;
        EXPECT_FALSE(std::isnan(y));
        lowest = std::min(lowest, y);
        highest = std::max(highest, y);
    }
    EXPECT_LT(std::abs(lowest), 0.2f);
    EXPECT_GT(highest - lowest, 0.05f); // the foot lifts
}

TEST(AnimRig, AppendClipsByBoneNameReordersAndFillsRest) {
    ModelData rig = legs();
    // The same skeleton listed in another order, one bone missing.
    ModelData src;
    src.bones.push_back(bone("Root", -1, glm::mat4(1.0f)));
    src.bones.push_back(bone("Pelvis", 0, at(0, 0.9f, 0)));
    src.bones.push_back(bone("Thigh_R", 1, at(0.1f, 0, 0)));
    src.bones.push_back(bone("Thigh_L", 1, at(-0.1f, 0, 0)));
    khy::ModelAnimation clip;
    clip.name = "Wiggle";
    clip.duration = 1.0f;
    clip.frames.assign(2, std::vector<glm::mat4>(src.bones.size(), glm::mat4(1.0f)));
    clip.frames[1][3] = at(-0.1f, 0.2f, 0); // Thigh_L lifts
    src.animations.push_back(clip);

    EXPECT_EQ(khy::appendClipsByBoneName(rig, src), 1u);
    ASSERT_EQ(rig.animations.size(), 1u);
    const khy::ModelAnimation& a = rig.animations[0];
    EXPECT_EQ(a.name, "Wiggle");
    ASSERT_EQ(a.frames[1].size(), rig.bones.size());
    const int thighL = rig.findBone("Thigh_L"), calfL = rig.findBone("calf_l");
    EXPECT_FLOAT_EQ(a.frames[1][static_cast<size_t>(thighL)][3].y, 0.2f);
    // Not in the source: stays at rest.
    EXPECT_FLOAT_EQ(a.frames[1][static_cast<size_t>(calfL)][3].y, -0.45f);
}

TEST(AnimRig, HumanArmReachesInFrontWithTheElbowDown) {
    const ModelData m = arms();
    Pose p = restPose(m);
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::TwoBoneChain l = khy::findChain(m, "upperarm_l", "lowerarm_l", "hand_l");
    const khy::HumanArm arm = khy::makeHumanArm(m, r, l);
    ASSERT_TRUE(arm.valid());
    EXPECT_FALSE(arm.left);
    khy::ArmGoal goal;
    goal.hand = glm::vec3(-0.15f, 1.3f, 0.4f); // in front of the right shoulder, a little low
    const khy::ArmResult res = khy::solveHumanArm(m, p, arm, goal);
    EXPECT_FALSE(res.limited);
    EXPECT_LT(glm::length(pos(m, p, r.end) - goal.hand), 0.005f);
    EXPECT_NEAR(glm::length(pos(m, p, r.lower) - pos(m, p, r.upper)), 0.3f, 1e-3f);
    EXPECT_NEAR(glm::length(pos(m, p, r.end) - pos(m, p, r.lower)), 0.25f, 1e-3f);
    EXPECT_LT(pos(m, p, r.lower).y, 1.38f); // the elbow hangs below the shoulder
}

TEST(AnimRig, HumanArmElbowOnlyBendsForward) {
    const ModelData m = arms();
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::TwoBoneChain l = khy::findChain(m, "upperarm_l", "lowerarm_l", "hand_l");
    const khy::HumanArm arm = khy::makeHumanArm(m, r, l);
    // Targets all round the shoulder, near and far, with elbow hints on every side.
    int n = 0;
    for (const float yaw : khy::stepsBelow<float>(-180.0f, 180.0f, 30.0f))
        for (const float pitch : khy::steps<float>(-80.0f, 80.0f, 40.0f))
            for (float reach : { 0.25f, 0.45f, 0.6f })
                for (const glm::vec3 hint : { glm::vec3(0, 3, 0), glm::vec3(0, -3, 0), glm::vec3(3, 1.4f, 0), glm::vec3(0, 1.4f, 3) }) {
                    Pose p = restPose(m);
                    const glm::vec3 shoulder = pos(m, p, r.upper);
                    const float y = glm::radians(yaw), x = glm::radians(pitch);
                    khy::ArmGoal goal;
                    goal.hand = shoulder + reach * glm::vec3(std::cos(x) * std::sin(y), std::sin(x), std::cos(x) * std::cos(y));
                    goal.elbowToward = hint;
                    khy::solveHumanArm(m, p, arm, goal);
                    const std::vector<glm::mat4> w = khy::poseToModel(m, p);
                    const glm::vec3 s = glm::vec3(w[static_cast<size_t>(r.upper)][3]), e = glm::vec3(w[static_cast<size_t>(r.lower)][3]), h = glm::vec3(w[static_cast<size_t>(r.end)][3]);
                    // The hinge as the upper arm carries it: the forearm turns about it the positive (forward) way.
                    const glm::vec3 hinge = glm::normalize(glm::mat3(w[static_cast<size_t>(r.upper)]) * arm.upperHinge);
                    const float bend = glm::dot(glm::cross(glm::normalize(e - s), glm::normalize(h - e)), hinge);
                    EXPECT_GE(bend, -1e-3f) << "yaw " << yaw << " pitch " << pitch << " reach " << reach;
                    // The elbow is a hinge: the forearm stays in the plane the hinge allows.
                    EXPECT_NEAR(glm::dot(glm::normalize(h - e), hinge), 0.0f, 1e-3f);
                    ++n;
                }
    EXPECT_EQ(n, 12 * 5 * 3 * 4);
}

TEST(AnimRig, HumanArmCannotReachThroughItsBack) {
    const ModelData m = arms();
    Pose p = restPose(m);
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::TwoBoneChain l = khy::findChain(m, "upperarm_l", "lowerarm_l", "hand_l");
    const khy::HumanArm arm = khy::makeHumanArm(m, r, l);
    // Behind the back on the other side: out of the shoulder's range.
    khy::ArmGoal goal;
    goal.hand = glm::vec3(0.3f, 1.4f, -0.4f);
    const khy::ArmResult res = khy::solveHumanArm(m, p, arm, goal);
    EXPECT_TRUE(res.limited);
    const glm::vec3 d = res.hand - pos(m, p, r.upper);
    // Right arm: out is -X. The hand stays within 135 degrees of straight ahead, on its own side.
    EXPECT_LT(std::atan2(-d.x, d.z), glm::radians(136.0f));
    EXPECT_GT(std::atan2(-d.x, d.z), glm::radians(-116.0f));
}

TEST(AnimRig, HumanArmForearmTakesTheTwistWithinItsRange) {
    const ModelData m = arms();
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::HumanArm arm = khy::makeHumanArm(m, r);
    khy::ArmGoal goal;
    goal.hand = glm::vec3(-0.75f, 1.4f, 0.0f); // straight out
    Pose base = restPose(m);
    const glm::quat neutral = khy::solveHumanArm(m, base, arm, goal).handRotation;
    for (float turn : { 60.0f, 140.0f }) {
        Pose p = restPose(m);
        // Turned about the forearm (straight out along -X).
        goal.handRotation = glm::angleAxis(glm::radians(turn), glm::vec3(-1, 0, 0)) * neutral;
        const khy::ArmResult res = khy::solveHumanArm(m, p, arm, goal);
        const glm::quat diff = res.handRotation * glm::inverse(neutral);
        const float got = glm::degrees(2.0f * std::acos(glm::clamp(std::abs(diff.w), 0.0f, 1.0f)));
        if (turn < 90.0f) {
            EXPECT_FALSE(res.limited);
            EXPECT_NEAR(got, turn, 0.5f);
        } else {
            EXPECT_TRUE(res.limited);
            EXPECT_NEAR(got, 90.0f + 15.0f, 0.5f); // pronation plus the wrist's own twist
        }
    }
}

// A hand turned a half turn about the forearm is +180 degrees one frame and -180 the next: the forearm must not flip between its
// two limits (+90 / -90) as the turn goes through it (task 45: the climb up over an edge turned the forearm 156 degrees in a frame).
TEST(AnimRig, HumanArmForearmDoesNotFlipWhenTheHandTurnsThroughAHalfTurn) {
    const ModelData m = arms();
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::HumanArm arm = khy::makeHumanArm(m, r);
    khy::ArmGoal goal;
    goal.hand = glm::vec3(-0.75f, 1.4f, 0.0f); // straight out
    Pose base = restPose(m);
    const glm::quat neutral = khy::solveHumanArm(m, base, arm, goal).handRotation;
    const int lower = r.lower;
    glm::quat last(1, 0, 0, 0);
    bool have = false;
    float worst = 0.0f;
    for (int turnStep = 0; 120.0f + float(turnStep) <= 240.0f; ++turnStep) { // through 180 (the same as -180)
        const float turn = 120.0f + float(turnStep);
        goal.handRotation = glm::angleAxis(glm::radians(turn), glm::vec3(-1, 0, 0)) * neutral;
        Pose p = restPose(m);
        khy::solveHumanArm(m, p, arm, goal);
        const glm::quat now = p[static_cast<size_t>(lower)].r;
        if (have) worst = std::max(worst, glm::degrees(2.0f * std::acos(glm::clamp(std::abs(glm::dot(last, now)), 0.0f, 1.0f))));
        last = now;
        have = true;
    }
    EXPECT_LT(worst, 8.0f) << "the forearm turned this much in one degree of the hand's turn";
}

// Task 45: a weight running down to 0 must leave the arm on the clip's, not 45 degrees off it until the weight is 0 and then drop it
// onto the clip in one frame (the climb's hands let go, the forearm and the upper arm popped).
TEST(AnimRig, HumanArmFadesBoneByBoneToTheClipAsTheWeightGoesToZero) {
    const ModelData m = arms();
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::HumanArm arm = khy::makeHumanArm(m, r);
    Pose clip = restPose(m);
    clip[static_cast<size_t>(r.upper)].r = glm::angleAxis(glm::radians(-50.0f), glm::vec3(0, 0, 1)) * glm::angleAxis(glm::radians(40.0f), glm::vec3(0, 1, 0)); // the clip's own arm, bent, elbow forward
    clip[static_cast<size_t>(r.lower)].r = glm::angleAxis(glm::radians(70.0f), glm::vec3(0, 1, 0));
    const glm::vec3 clipHand = pos(m, clip, r.end);
    const auto turn = [](const glm::quat& a, const glm::quat& b) { return glm::degrees(2.0f * std::acos(glm::clamp(std::abs(glm::dot(a, b)), 0.0f, 1.0f))); };
    float worstAtLowWeight = 0.0f, atFull = 0.0f;
    for (float w : { 0.02f, 0.05f, 0.1f, 1.0f }) {
        khy::ArmGoal goal;
        goal.hand = clipHand + glm::vec3(0.0f, -0.1f, 0.05f); // asked to be elsewhere; at a small weight hardly
        goal.weight = w;
        Pose p = clip;
        khy::solveHumanArm(m, p, arm, goal);
        const float off = std::max(turn(p[static_cast<size_t>(r.upper)].r, clip[static_cast<size_t>(r.upper)].r), turn(p[static_cast<size_t>(r.lower)].r, clip[static_cast<size_t>(r.lower)].r));
        if (w < 0.5f) worstAtLowWeight = std::max(worstAtLowWeight, off);
        else atFull = off;
    }
    EXPECT_LT(worstAtLowWeight, 15.0f) << "at a weight of at most 0.1 the arm sat this far from the clip's";
    EXPECT_GT(atFull, worstAtLowWeight) << "(at full weight it is the solver's own)";
}

// Task 45: the hand under the shoulder, the arm hanging straight: the elbow's natural side is not defined there and turned half a circle
// as the hand moved a few centimetres. With ArmGoal::elbowFromClip the clip's own side is the base, so the elbow moves with the hand.
TEST(AnimRig, HumanArmElbowFromClipDoesNotSpinWhereTheArmHangsStraight) {
    const ModelData m = arms();
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::HumanArm arm = khy::makeHumanArm(m, r);
    Pose clip = restPose(m);
    clip[static_cast<size_t>(r.upper)].r = glm::angleAxis(glm::radians(-70.0f), glm::vec3(0, 0, 1)) * glm::angleAxis(glm::radians(30.0f), glm::vec3(0, 1, 0)); // hanging, the elbow forward
    clip[static_cast<size_t>(r.lower)].r = glm::angleAxis(glm::radians(60.0f), glm::vec3(0, 1, 0));
    float worstSpin[2] = { 0.0f, 0.0f };
    for (int fromClip = 0; fromClip < 2; ++fromClip) {
        glm::vec3 last(0.0f);
        bool have = false;
        for (int dxStep = 0; -0.12f + float(dxStep) * 0.01f <= 0.12f; ++dxStep) { // the hand passes through the arm's natural hanging line, half a metre from the shoulder
            const float dx = -0.12f + float(dxStep) * 0.01f;
            khy::ArmGoal goal;
            goal.hand = glm::vec3(-0.36f + dx, 0.94f, -0.07f); // along the natural elbow direction (down, a little out and back) at dx = 0
            goal.elbowFromClip = fromClip == 1;
            Pose p = clip;
            khy::solveHumanArm(m, p, arm, goal);
            const glm::vec3 elbow = pos(m, p, r.lower);
            if (have) worstSpin[fromClip] = std::max(worstSpin[fromClip], glm::length(elbow - last));
            last = elbow;
            have = true;
        }
    }
    std::printf("[ arm ] the elbow moved at most %.1f cm per centimetre of the hand's travel (natural side), %.1f cm (the clip's side)\n", double(worstSpin[0] * 100.0f), double(worstSpin[1] * 100.0f));
    EXPECT_LT(worstSpin[1], 0.04f) << "the elbow spun while the hand moved a centimetre";
    EXPECT_LT(worstSpin[1], worstSpin[0]);
}

// Task 45: a hand that goes round behind the shoulder (the climb's pinned hands, the shoulders going past them) is asked to be at
// +179 degrees one frame and -179 the next: the range clamp sent the upper arm from one limit to the other, 200 degrees, in a step.
TEST(AnimRig, HumanArmUpperArmDoesNotJumpWhenTheHandGoesRoundBehindTheShoulder) {
    const ModelData m = arms();
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::HumanArm arm = khy::makeHumanArm(m, r);
    const glm::vec3 shoulder(-0.2f, 1.4f, 0.0f);
    glm::quat last(1, 0, 0, 0);
    bool have = false;
    float worst = 0.0f;
    for (int deg = 0; deg <= 360; ++deg) { // all the way round, level with the shoulder, 0.4 m out
        const float a = glm::radians(static_cast<float>(deg));
        khy::ArmGoal goal;
        goal.hand = shoulder + 0.4f * glm::vec3(std::sin(a), -0.15f, std::cos(a));
        Pose p = restPose(m);
        khy::solveHumanArm(m, p, arm, goal);
        const glm::quat now = p[static_cast<size_t>(r.upper)].r;
        if (have) worst = std::max(worst, glm::degrees(2.0f * std::acos(glm::clamp(std::abs(glm::dot(last, now)), 0.0f, 1.0f))));
        last = now;
        have = true;
    }
    EXPECT_LT(worst, 12.0f) << "the upper arm turned this much for one degree of the hand's direction";
}

// VRM avatars (VRoid) and MakeHuman's rig pair with the UE-style names,
// so the anime and the realistic person play the same clips.
TEST(AnimRig, CanonicalNamesPairVrmAndMakeHuman) {
    EXPECT_EQ(khy::canonicalBoneName("J_Bip_C_Hips"), "pelvis");
    EXPECT_EQ(khy::canonicalBoneName("J_Bip_L_UpperArm"), "upperarm_l");
    EXPECT_EQ(khy::canonicalBoneName("J_Bip_R_LowerLeg"), "calf_r");
    EXPECT_EQ(khy::canonicalBoneName("J_Bip_L_Little2"), "pinky_02_l");
    EXPECT_EQ(khy::canonicalBoneName("J_Bip_C_UpperChest"), "spine_03");
    EXPECT_EQ(khy::canonicalBoneName("upperarm01.L"), "upperarm_l");
    EXPECT_EQ(khy::canonicalBoneName("finger2-3.R"), "index_03_r");
    EXPECT_EQ(khy::canonicalBoneName("wrist.L"), khy::canonicalBoneName("J_Bip_L_Hand"));
    EXPECT_EQ(khy::canonicalBoneName("spine05"), khy::canonicalBoneName("J_Bip_C_Spine"));
    EXPECT_EQ(khy::canonicalBoneName("root"), "root"); // UE's root stays the root
    // MakeHuman's hips are its root: paired as the pelvis on a skeleton without one.
    khy::ModelData mh, vrm;
    for (const char* n : { "root", "spine05", "upperarm01.L" }) mh.bones.push_back({ n, -1 });
    for (const char* n : { "J_Bip_C_Hips", "J_Bip_C_Spine", "J_Bip_L_UpperArm" }) vrm.bones.push_back({ n, -1 });
    const khy::BoneMatch m = khy::matchBones(vrm, mh);
    EXPECT_EQ(m.matched, 3);
    EXPECT_EQ(m.sourceOf[0], 0);
}

// ---------------------------------------------------------------------
// Mirroring and bone aliases (the AnimPlayer round, docs/ANIMATION_PLAYER.md)

namespace {

// A pelvis with a thigh each side (+X is the character's left: it faces +Z).
khy::ModelData mirrorRig(const char* left = "thigh_l", const char* right = "thigh_r") {
    khy::ModelData m;
    khy::ModelBone pelvis;
    pelvis.name = "pelvis";
    pelvis.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(0, 1, 0));
    m.bones.push_back(pelvis);
    khy::ModelBone l;
    l.name = left;
    l.parent = 0;
    l.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(0.1f, 0, 0));
    m.bones.push_back(l);
    khy::ModelBone r = l;
    r.name = right;
    r.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(-0.1f, 0, 0));
    m.bones.push_back(r);
    return m;
}

} // namespace

TEST(AnimMirror, PairsBonesBySide) {
    const khy::ModelData m = mirrorRig();
    const std::vector<int> p = khy::mirrorBones(m);
    EXPECT_EQ(p, (std::vector<int>{0, 2, 1}));
    // A rig whose names nothing recognises pairs once they're named.
    const khy::ModelData odd = mirrorRig("Leg_A", "Leg_B");
    EXPECT_EQ(khy::mirrorBones(odd), (std::vector<int>{0, 1, 2}));
    EXPECT_EQ(khy::mirrorBones(odd, {{"Leg_A", "thigh_l"}, {"Leg_B", "thigh_r"}}), (std::vector<int>{0, 2, 1}));
}

TEST(AnimMirror, TheOtherSideMovesAndTwistsTurnTheOtherWay) {
    const khy::ModelData m = mirrorRig();
    khy::ModelAnimation clip;
    clip.name = "Kick";
    clip.duration = 0.0f;
    // The left thigh swings forward (about X) and twists (about Y); the pelvis slides left.
    const glm::mat4 swing = glm::rotate(glm::mat4(1.0f), glm::radians(30.0f), glm::vec3(1, 0, 0)) *
                            glm::rotate(glm::mat4(1.0f), glm::radians(20.0f), glm::vec3(0, 1, 0));
    clip.frames.push_back({glm::translate(glm::mat4(1.0f), glm::vec3(0.2f, 1, 0)), m.bones[1].localRest * swing, m.bones[2].localRest});
    const khy::ModelAnimation mir = khy::mirrorAnimation(m, clip);
    EXPECT_EQ(mir.name, "Kick_Mirror");
    ASSERT_EQ(mir.frames.size(), 1u);
    const auto& f = mir.frames[0];
    EXPECT_NEAR(f[0][3].x, -0.2f, 1e-5f); // the pelvis slides right instead
    EXPECT_NEAR(f[0][3].y, 1.0f, 1e-5f);
    // Left thigh at rest, right thigh swung forward with the twist the other way.
    const glm::quat left = glm::quat_cast(glm::mat3(f[1]));
    EXPECT_NEAR(std::abs(left.w), 1.0f, 1e-5f);
    const glm::mat4 want = m.bones[2].localRest * glm::rotate(glm::mat4(1.0f), glm::radians(30.0f), glm::vec3(1, 0, 0)) *
                           glm::rotate(glm::mat4(1.0f), glm::radians(-20.0f), glm::vec3(0, 1, 0));
    for (int c = 0; c < 4; ++c)
        for (int r = 0; r < 4; ++r) EXPECT_NEAR(f[2][c][r], want[c][r], 1e-5f) << c << "," << r;
    // Mirroring twice gives the clip back.
    const khy::ModelAnimation back = khy::mirrorAnimation(m, mir);
    for (size_t b = 0; b < 3; ++b)
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r) EXPECT_NEAR(back.frames[0][b][c][r], clip.frames[0][b][c][r], 1e-5f);
}

TEST(AnimMirror, AliasesLetOddRigsRetarget) {
    const khy::ModelData a = mirrorRig();
    const khy::ModelData odd = mirrorRig("Leg_A", "Leg_B");
    EXPECT_EQ(khy::matchBones(a, odd).matched, 1); // only the pelvis
    const khy::BoneMatch m = khy::matchBones(a, odd, {}, {{"Leg_A", "thigh_l"}, {"Leg_B", "thigh_r"}});
    EXPECT_EQ(m.matched, 3);
    EXPECT_EQ(m.sourceOf[1], 1);
    EXPECT_TRUE(khy::isHumanBoneName("index_02_l"));
    EXPECT_TRUE(khy::isHumanBoneName("spine_03"));
    EXPECT_FALSE(khy::isHumanBoneName("upperarm_twist_01_l"));
}

// Blink's low poly humans (Advanced Skeleton: "_M" middle bones, a sided
// "Hip" is the thigh) and Fighting Motions' plain sided rig.
TEST(AnimRig, CanonicalNamesForAdvancedSkeletonAndFightingRigs) {
    EXPECT_EQ(khy::canonicalBoneName("Root_M"), "pelvis");
    EXPECT_EQ(khy::canonicalBoneName("Spine1_M"), "spine_01");
    EXPECT_EQ(khy::canonicalBoneName("Spine2_M"), "spine_02");
    EXPECT_EQ(khy::canonicalBoneName("Chest_M"), "spine_03");
    EXPECT_EQ(khy::canonicalBoneName("Neck_M"), "neck_01");
    EXPECT_EQ(khy::canonicalBoneName("Head_M"), "head");
    EXPECT_EQ(khy::canonicalBoneName("Scapula_R"), "clavicle_r");
    EXPECT_EQ(khy::canonicalBoneName("Shoulder_R"), "upperarm_r");
    EXPECT_EQ(khy::canonicalBoneName("Elbow_L"), "lowerarm_l");
    EXPECT_EQ(khy::canonicalBoneName("Wrist_L"), "hand_l");
    EXPECT_EQ(khy::canonicalBoneName("IndexFinger2_L"), "index_02_l");
    EXPECT_EQ(khy::canonicalBoneName("ThumbFinger1_R"), "thumb_01_r");
    EXPECT_EQ(khy::canonicalBoneName("PinkyFinger3_L"), "pinky_03_l");
    EXPECT_EQ(khy::canonicalBoneName("Hip_L"), "thigh_l");
    EXPECT_EQ(khy::canonicalBoneName("Knee_R"), "calf_r");
    EXPECT_EQ(khy::canonicalBoneName("Ankle_L"), "foot_l");
    EXPECT_EQ(khy::canonicalBoneName("Toes_R"), "ball_r");
    // Fighting Motions
    EXPECT_EQ(khy::canonicalBoneName("Hip"), "pelvis");
    EXPECT_EQ(khy::canonicalBoneName("Body"), "spine_01");
    EXPECT_EQ(khy::canonicalBoneName("Collar_L"), "clavicle_l");
    EXPECT_EQ(khy::canonicalBoneName("ForeArm_R"), "lowerarm_r");
    EXPECT_EQ(khy::canonicalBoneName("Hand_L"), "hand_l");
    EXPECT_EQ(khy::canonicalBoneName("Thigh_R"), "thigh_r");
    EXPECT_EQ(khy::canonicalBoneName("Shin_L"), "calf_l");
    EXPECT_EQ(khy::canonicalBoneName("Toe_R"), "ball_r");
    // Unchanged: Synty's and UAL's own.
    EXPECT_EQ(khy::canonicalBoneName("UpperLeg_L"), "thigh_l");
    EXPECT_EQ(khy::canonicalBoneName("IndexFinger_01_R"), "index_01_r");
    EXPECT_EQ(khy::canonicalBoneName("ball_l"), "ball_l");
}

// 3ds Max Biped: Explosive's Mecanim packs and Everyday Motion.
TEST(AnimRig, CanonicalNamesForBipedRigs) {
    EXPECT_EQ(khy::canonicalBoneName("B_Pelvis"), "pelvis");
    EXPECT_EQ(khy::canonicalBoneName("B_Spine"), "spine_01");
    EXPECT_EQ(khy::canonicalBoneName("B_Spine2"), "spine_03");
    EXPECT_EQ(khy::canonicalBoneName("B_L_Clavicle"), "clavicle_l");
    EXPECT_EQ(khy::canonicalBoneName("B_R_UpperArm"), "upperarm_r");
    EXPECT_EQ(khy::canonicalBoneName("B_L_Forearm"), "lowerarm_l");
    EXPECT_EQ(khy::canonicalBoneName("B_L_Finger0"), "thumb_01_l");
    EXPECT_EQ(khy::canonicalBoneName("B_L_Finger02"), "thumb_03_l");
    EXPECT_EQ(khy::canonicalBoneName("B_R_Finger11"), "index_02_r");
    EXPECT_EQ(khy::canonicalBoneName("B_R_Finger42"), "pinky_03_r");
    EXPECT_EQ(khy::canonicalBoneName("B_L_Toe0"), "ball_l");
    EXPECT_EQ(khy::canonicalBoneName("Bip001 Pelvis"), "pelvis");
    EXPECT_EQ(khy::canonicalBoneName("Bip001 L Forearm"), "lowerarm_l");
    EXPECT_EQ(khy::canonicalBoneName("Bip001 R Calf"), "calf_r");
    EXPECT_EQ(khy::canonicalBoneName("Bip001 L Finger21"), "middle_02_l");
}

// A clip file whose skeleton hangs a bone under another parent (a helper
// between two bones) still poses the rig where the clip puts each bone.
TEST(AnimRig, ClipsByBoneNameGoThroughModelSpace) {
    khy::ModelData rig;
    rig.bones.push_back(khy::ModelBone{ "hip", -1, glm::translate(glm::mat4(1.0f), glm::vec3(0, 1, 0)), glm::mat4(1.0f) });
    rig.bones.push_back(khy::ModelBone{ "leg", 0, glm::translate(glm::mat4(1.0f), glm::vec3(0, -0.5f, 0)), glm::mat4(1.0f) });
    khy::ModelData clip;
    clip.bones.push_back(khy::ModelBone{ "hip", -1, glm::translate(glm::mat4(1.0f), glm::vec3(0, 1, 0)), glm::mat4(1.0f) });
    clip.bones.push_back(khy::ModelBone{ "helper", 0, glm::translate(glm::mat4(1.0f), glm::vec3(0.2f, 0, 0)), glm::mat4(1.0f) });
    clip.bones.push_back(khy::ModelBone{ "leg", 1, glm::translate(glm::mat4(1.0f), glm::vec3(-0.2f, -0.5f, 0)), glm::mat4(1.0f) });
    khy::ModelAnimation a;
    a.name = "lift";
    // The hip up 0.1: the leg goes with it, wherever its local says.
    a.frames = { { glm::translate(glm::mat4(1.0f), glm::vec3(0, 1.1f, 0)), clip.bones[1].localRest, clip.bones[2].localRest } };
    clip.animations.push_back(a);
    ASSERT_EQ(khy::appendClipsByBoneName(rig, clip), 1u);
    const std::vector<glm::mat4>& f = rig.animations[0].frames[0];
    const glm::mat4 legWorld = f[0] * f[1];
    EXPECT_NEAR(legWorld[3].x, 0.0f, 1e-5f);
    EXPECT_NEAR(legWorld[3].y, 0.6f, 1e-5f);
}

// Warrior Animations' "Warrior.FBX": a plain 3ds Max Biped, "Bip01 ...".
TEST(AnimRig, CanonicalNamesForBip01Rigs) {
    const std::pair<const char*, const char*> names[] = {
        { "Bip01 Pelvis", "pelvis" },        { "Bip01 Spine", "spine_01" },      { "Bip01 Spine1", "spine_02" },
        { "Bip01 Neck", "neck_01" },         { "Bip01 Head", "head" },           { "Bip01 R Clavicle", "clavicle_r" },
        { "Bip01 R UpperArm", "upperarm_r" }, { "Bip01 R Forearm", "lowerarm_r" }, { "Bip01 R Hand", "hand_r" },
        { "Bip01 L Thigh", "thigh_l" },      { "Bip01 L Calf", "calf_l" },       { "Bip01 L Foot", "foot_l" },
        { "Bip01 L Toe0", "ball_l" },
    };
    for (const auto& [from, to] : names) EXPECT_EQ(khy::canonicalBoneName(from), to) << from;
}

// A hand swung up over the shoulder with an elbow hint on the far side of the swivel circle: the elbow moves
// smoothly (it flipped 0.2 m in one frame, 674 m/s^2 at 60 fps, B23).
TEST(AnimRig, HumanArmElbowHintDoesNotFlipWhileTheHandPassesOverTheShoulder) {
    const ModelData m = arms();
    const khy::TwoBoneChain r = khy::findChain(m, "upperarm_r", "lowerarm_r", "hand_r");
    const khy::TwoBoneChain l = khy::findChain(m, "upperarm_l", "lowerarm_l", "hand_l");
    const khy::HumanArm arm = khy::makeHumanArm(m, r, l);
    for (const bool hint : { false, true }) {
        Pose p = restPose(m);
        glm::vec3 e1(0.0f), e2(0.0f);
        float worst = 0.0f;
        for (int f = 0; f <= 60; ++f) {
            const float a = glm::radians(10.0f + 170.0f * float(f) / 60.0f); // ahead, up, behind
            khy::ArmGoal g;
            g.hand = glm::vec3(-0.16f, 1.4f + 0.5f * std::sin(a) + 0.03f, 0.5f * std::cos(a));
            if (hint) g.elbowToward = glm::vec3(-0.5f, 1.4f, -0.2f);
            khy::solveHumanArm(m, p, arm, g);
            const glm::vec3 e = pos(m, p, r.lower);
            if (f >= 2) worst = std::max(worst, glm::length(e - 2.0f * e1 + e2) * 3600.0f);
            e2 = e1;
            e1 = e;
        }
        EXPECT_LT(worst, 150.0f) << (hint ? "with" : "without") << " a hint";
    }
}

TEST(AnimRig, TheJumpClipsArmsComeDownInTheAir) {
    // G108: UAL 1's Jump_Loop holds the hands level with the shoulders, 0.48 m out (a T-pose in the air).
    namespace fs = std::filesystem;
    const fs::path ual = fs::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
    if (!fs::exists(ual)) GTEST_SKIP() << "UAL 1 not installed";
    const ModelData src = khy::loadModel(ual.string());
    const khy::AnimationSet set(src);
    const int loop = set.find("Jump_Loop"), idle = set.find("Idle_Loop");
    ASSERT_GE(loop, 0);
    ASSERT_GE(idle, 0);
    for (const char* side : { "l", "r" }) {
        const int hand = src.findBone(std::string("hand_") + side), sh = src.findBone(std::string("upperarm_") + side),
                  lower = src.findBone(std::string("lowerarm_") + side);
        Pose p;
        set.sample(loop, 0.6f, true, p);
        const float elbowBefore = glm::length(pos(src, p, hand) - pos(src, p, lower));
        EXPECT_GT(pos(src, p, hand).y - pos(src, p, sh).y, -0.15f) << "the clip still holds the arm out (else this test is moot)";
        khy::lowerArmsInAir(src, p, 1.0f);
        const float drop = pos(src, p, sh).y - pos(src, p, hand).y, reach = glm::length(pos(src, p, hand) - pos(src, p, sh));
        EXPECT_GT(drop / reach, std::sin(glm::radians(45.0f))) << side << ": the hand hangs well below the shoulder";
        EXPECT_NEAR(glm::length(pos(src, p, hand) - pos(src, p, lower)), elbowBefore, 1e-3f) << "the forearm keeps its length";
        // An arm already down (the idle) is left as the clip has it.
        Pose q, q0;
        set.sample(idle, 0.0f, true, q);
        q0 = q;
        khy::lowerArmsInAir(src, q, 1.0f);
        EXPECT_LT(glm::length(pos(src, q, hand) - pos(src, q0, hand)), 1e-4f);
    }
}

// ---- M47/M48 (KD): the two-hand elbow hint, joint ranges, bone chains on a surface ------------------------------
#include "khy/TwoHandBody.h"
#include "khy/Equipment.h"

// The forearm as the hand sees it at rest: a hand turned 90 degrees about Z sees an X forearm as -Y.
TEST(TwoHandBodyForearm, ForearmInHandSpace) {
    std::vector<glm::mat4> rest(2, glm::mat4(1.0f));
    rest[1] = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0.25f, 0.0f, 0.0f)), glm::half_pi<float>(), glm::vec3(0, 0, 1));
    glm::vec3 dir;
    const float len = khy::forearmInHand(rest, 0, 1, dir);
    EXPECT_NEAR(len, 0.25f, 1e-5f);
    EXPECT_NEAR(dir.x, 0.0f, 1e-5f);
    EXPECT_NEAR(dir.y, -1.0f, 1e-5f);
    glm::vec3 none;
    EXPECT_EQ(khy::forearmInHand(rest, -1, 1, none), 0.0f);
}

// A turn past the swing limit is cut back to it; one inside is kept.
TEST(TwoHandBodyForearm, ClampSwingTwist) {
    const glm::quat rest(1, 0, 0, 0);
    const glm::vec3 axis(1, 0, 0);
    const glm::quat bent = glm::angleAxis(glm::radians(100.0f), glm::vec3(0, 0, 1)); // a swing (off the X axis)
    const glm::quat cut = khy::clampSwingTwist(bent, rest, axis, 70.0f, 105.0f);
    EXPECT_NEAR(glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(cut.w)))), 70.0f, 0.1f);
    const glm::quat small = glm::angleAxis(glm::radians(30.0f), glm::vec3(0, 0, 1));
    EXPECT_NEAR(std::abs(glm::dot(khy::clampSwingTwist(small, rest, axis, 70.0f, 105.0f), small)), 1.0f, 1e-5f);
    const glm::quat twisted = glm::angleAxis(glm::radians(150.0f), axis); // a twist about the forearm
    const glm::quat tcut = khy::clampSwingTwist(twisted, rest, axis, 70.0f, 105.0f);
    EXPECT_NEAR(glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(tcut.w)))), 105.0f, 0.1f);
}

namespace {
// A straight three-bone chain along +X from the origin, each bone 0.1 m.
khy::ModelData chainRig() {
    khy::ModelData m;
    m.bones.resize(3);
    for (int i = 0; i < 3; ++i) {
        m.bones[static_cast<size_t>(i)].name = "b" + std::to_string(i);
        m.bones[static_cast<size_t>(i)].parent = i - 1;
    }
    return m;
}
khy::Pose chainPose() {
    khy::Pose p(3);
    p[1].t = glm::vec3(0.1f, 0.0f, 0.0f);
    p[2].t = glm::vec3(0.1f, 0.0f, 0.0f);
    return p;
}
} // namespace

// Any chain bends toward the surface only until it touches; one that starts inside bends back out to it.
TEST(BendChain, ConformsAndBacksOut) {
    const khy::ModelData rig = chainRig();
    khy::GripSurface floor; // a slab under the chain: its top at y = -0.05
    khy::GripSurface::Box b;
    b.frame = glm::translate(glm::mat4(1.0f), glm::vec3(0.1f, -0.55f, 0.0f));
    b.half = glm::vec3(1.0f, 0.5f, 1.0f);
    floor.boxes.push_back(b);
    khy::BendChain c;
    c.bones = { 0, 1, 2 };
    c.tipLength = 0.1f;
    c.maxDegrees = { 90.0f, 90.0f, 90.0f };
    c.bendToward = glm::vec3(0, -1, 0);
    c.radius = 0.01f;
    khy::Pose pose = chainPose();
    const int touched = khy::conformChain(rig, pose, khy::poseToModel(rig, pose), c, floor, 1.0f);
    EXPECT_GE(touched, 1);
    const std::vector<glm::mat4> w = khy::poseToModel(rig, pose);
    for (int i = 0; i < 3; ++i) EXPECT_GE(w[static_cast<size_t>(i)][3].y, -0.05f + c.radius - 0.004f) << i;
    for (int i = 0; i < 2; ++i)
        EXPECT_LT(khy::surfaceDepth({ glm::vec3(w[static_cast<size_t>(i)][3]), glm::vec3(w[static_cast<size_t>(i) + 1][3]), c.radius }, floor), 0.004f);
    // Starting in it: the slab's top at y = +0.02 over the tip's half. With room to bend back, it ends out of it.
    khy::GripSurface high;
    khy::GripSurface::Box hb;
    hb.frame = glm::translate(glm::mat4(1.0f), glm::vec3(0.35f, -0.48f, 0.0f));
    hb.half = glm::vec3(0.1f, 0.5f, 1.0f);
    high.boxes.push_back(hb);
    khy::Pose p2 = chainPose();
    c.maxDegrees = { 0.0f, 0.0f, 0.0f };
    c.extendDegrees = { 0.0f, 0.0f, 60.0f };
    const std::vector<glm::mat4> w0 = khy::poseToModel(rig, p2);
    const float before = khy::surfaceDepth({ glm::vec3(w0[2][3]), glm::vec3(w0[2][3]) + glm::vec3(0.1f, 0, 0), c.radius }, high);
    EXPECT_GT(before, 0.01f);
    khy::conformChain(rig, p2, w0, c, high, 1.0f);
    const std::vector<glm::mat4> w2 = khy::poseToModel(rig, p2);
    const glm::vec3 tip = glm::vec3(w2[2][3]) + glm::mat3(w2[2]) * glm::vec3(0.1f, 0, 0);
    EXPECT_LT(khy::surfaceDepth({ glm::vec3(w2[2][3]), tip, c.radius }, high), 0.002f);
}

// Kees 2026-11-29: a bone is picked and saved by itself, never by a name two things can share. Two bones named
// "hand_l" (a rig with a helper of the same name) get keys "hand_l" and "hand_l#2", each leading back to its own bone.
TEST(AnimRig, BoneKeysTellSameNamedBonesApart) {
    ModelData m;
    m.bones.push_back(bone("Root", -1, glm::mat4(1.0f)));
    m.bones.push_back(bone("hand_l", 0, at(0.2f, 1.0f, 0.0f)));
    m.bones.push_back(bone("hand_l", 1, at(0.1f, 0.0f, 0.0f)));
    m.bones.push_back(bone("Custom_Bit", 0, at(0.0f, 1.5f, 0.0f)));
    EXPECT_EQ(boneKey(m, 1), "hand_l");
    EXPECT_EQ(boneKey(m, 2), "hand_l#2");
    EXPECT_EQ(boneOfKey(m, boneKey(m, 1)), 1);
    EXPECT_EQ(boneOfKey(m, boneKey(m, 2)), 2);
    for (int b = 0; b < int(m.bones.size()); ++b) EXPECT_EQ(boneOfKey(m, boneKey(m, b)), b) << m.bones[size_t(b)].name;
    EXPECT_EQ(boneOfKey(m, "hand_l#3"), -1); // no third one
    EXPECT_EQ(boneOfKey(m, "Hand_L"), 1);    // any spelling canonicalBoneName knows
    EXPECT_EQ(boneOfKey(m, "nope"), -1);
    EXPECT_EQ(boneKey(m, 7), "");
}

// Kees 2026-11-30: running with the hammer flung the arm about. The still bones keep the standing pose's turn, the
// others the run's; half the weight is half way; a name the rig lacks is skipped.
TEST(AnimRig, StillBonesKeepTheStandingTurn) {
    ModelData m;
    m.bones.push_back(bone("Root", -1, glm::mat4(1.0f)));
    m.bones.push_back(bone("upperarm_r", 0, at(0.2f, 1.4f, 0.0f)));
    m.bones.push_back(bone("lowerarm_r", 1, at(0.3f, 0.0f, 0.0f)));
    const glm::quat swing = glm::angleAxis(glm::radians(60.0f), glm::vec3(1, 0, 0));
    Pose run(3), stand(3);
    for (khy::BoneTRS& b : run) b.r = swing;
    EXPECT_EQ(holdBonesStill(m, run, stand, { "UpperArm_R", "lowerarm_r", "no_such_bone" }), 2);
    EXPECT_NEAR(glm::angle(run[1].r), 0.0f, 1e-4f);
    EXPECT_NEAR(glm::angle(run[2].r), 0.0f, 1e-4f);
    EXPECT_NEAR(glm::angle(run[0].r), glm::radians(60.0f), 1e-4f); // not listed: the run's own
    Pose half(3);
    for (khy::BoneTRS& b : half) b.r = swing;
    holdBonesStill(m, half, stand, { "upperarm_r" }, 0.5f);
    EXPECT_NEAR(glm::angle(half[1].r), glm::radians(30.0f), 1e-3f);
    EXPECT_EQ(holdBonesStill(m, half, stand, { "upperarm_r" }, 0.0f), 0);
}

TEST(AnimRig, SwingArmOutMovesTheHandAwayFromTheBody) {
    ModelData m;
    m.bones.push_back(bone("Root", -1, glm::mat4(1.0f)));
    m.bones.push_back(bone("upperarm_r", 0, at(0.2f, 1.4f, 0.0f)));
    m.bones.push_back(bone("lowerarm_r", 1, at(0.0f, -0.3f, 0.0f)));
    m.bones.push_back(bone("hand_r", 2, at(0.0f, -0.3f, 0.0f)));
    for (const float side : { 1.0f, -1.0f }) { // the arm on the right of the body, then on its left
        Pose pose(4);
        pose[1].t = glm::vec3(0.2f * side, 1.4f, 0.0f);
        pose[2].t = glm::vec3(0.0f, -0.3f, 0.0f);
        pose[3].t = glm::vec3(0.0f, -0.3f, 0.0f);
        ASSERT_TRUE(swingArmOut(m, pose, 1, 3, glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.0f, 0.0f, 1.0f), 20.0f));
        const glm::vec3 hand(poseToModel(m, pose)[3][3]);
        EXPECT_NEAR(std::abs(hand.x), 0.2f + 0.6f * std::sin(glm::radians(20.0f)), 1e-3f); // out, not into the body
        EXPECT_GT(hand.x * side, 0.2f);
    }
    Pose bad(4);
    EXPECT_FALSE(swingArmOut(m, bad, 1, 9, glm::vec3(0.0f), glm::vec3(0, 0, 1), 10.0f));
}

TEST(AnimRig, TurnBonesAddsAHoldPoseInTheBonesOwnAxes) {
    ModelData m;
    m.bones.push_back(bone("Root", -1, glm::mat4(1.0f)));
    m.bones.push_back(bone("upperarm_r", 0, at(0.2f, 1.4f, 0.0f)));
    Pose pose(2);
    pose[1].r = glm::angleAxis(glm::radians(30.0f), glm::vec3(0, 0, 1));
    EXPECT_EQ(turnBones(m, pose, { { "UpperArm_R", glm::vec3(0.0f, 0.0f, 20.0f) }, { "nope", glm::vec3(1.0f) } }), 1);
    EXPECT_NEAR(glm::degrees(glm::angle(pose[1].r)), 50.0f, 1e-3f); // 30 + 20 about the same axis
    EXPECT_EQ(turnBones(m, pose, { { "upperarm_r", glm::vec3(0.0f, 0.0f, 20.0f) } }, 0.0f), 0);
}

// The engine's hold in hand (khy/HoldInHand.h), as every game's player uses it: the hold pose on while standing, the
// still bones keep the standing pose once it moves (eased in), nothing while the game moves the arm itself.
TEST(AnimRig, HoldInHandKeepsStillBonesAndAddsTheHoldPose) {
    ModelData m;
    m.bones.push_back(bone("Root", -1, glm::mat4(1.0f)));
    m.bones.push_back(bone("upperarm_r", 0, at(0.2f, 1.4f, 0.0f)));
    khy::interact::Entry e;
    e.stillBones = { "upperarm_r" };
    e.holdPose["upperarm_r"] = glm::vec3(0.0f, 0.0f, 10.0f);
    khy::HoldInHand arm;
    arm.set(m, &e, 1);
    ASSERT_TRUE(arm.active());
    Pose stand(2);
    Pose pose = stand;
    arm.apply(m, pose, 1.0f / 60.0f, false, true); // standing: the hold pose alone
    EXPECT_NEAR(glm::degrees(glm::angle(pose[1].r)), 10.0f, 1e-3f);
    // Running: the clip swings the arm 40 degrees; after half a second the standing pose is kept (plus the hold pose).
    float w = 0.0f;
    for (int i = 0; i < 30; ++i) {
        pose = stand;
        pose[1].r = glm::angleAxis(glm::radians(40.0f), glm::vec3(1, 0, 0));
        w = arm.apply(m, pose, 1.0f / 60.0f, true, true);
    }
    EXPECT_NEAR(w, 1.0f, 1e-4f);
    EXPECT_NEAR(glm::degrees(glm::angle(pose[1].r)), 10.0f, 1e-2f);
    // The game's own arm move (a strike): left alone.
    pose = stand;
    pose[1].r = glm::angleAxis(glm::radians(40.0f), glm::vec3(1, 0, 0));
    arm.apply(m, pose, 1.0f / 60.0f, true, false);
    EXPECT_NEAR(glm::degrees(glm::angle(pose[1].r)), 40.0f, 1e-3f);
    arm.set(m, nullptr, 1);
    EXPECT_FALSE(arm.active());
    // Followed: a change saved in the editor shows while it is held (read again within a quarter second).
    khy::interact::Entry live;
    arm.follow([&live] { return &live; });
    pose = stand;
    arm.apply(m, pose, 1.0f / 60.0f, false, true);
    EXPECT_FALSE(arm.active());
    live.holdPose["upperarm_r"] = glm::vec3(0.0f, 0.0f, 25.0f);
    for (int i = 0; i < 20; ++i) {
        pose = stand;
        arm.apply(m, pose, 1.0f / 60.0f, false, true);
    }
    EXPECT_NEAR(glm::degrees(glm::angle(pose[1].r)), 25.0f, 1e-3f);
}

// G335 (KD barrow tip): the whole body leaned from the ankles. The shoulder (1.45 m up over the ankles) goes forward by
// 1.45 sin 20 and down by 1.45 (1 - cos 20); the soles keep their turn; the lean that brings a shoulder within an arm's
// reach of grips 1.0 m ahead and 1.75 m up is the least one that does.
TEST(TwoHandBodyLean, TheBodyLeansFromTheAnklesAndTheSolesStayFlat) {
    ModelData m = legs();
    const int spine = static_cast<int>(m.bones.size());
    m.bones.push_back(bone("spine_01", 1, at(0, 0.1f, 0)));
    const int shoulder = static_cast<int>(m.bones.size());
    m.bones.push_back(bone("upperarm_l", spine, at(0.0f, 0.45f, 0)));
    Pose pose = restPose(m);
    const int footL = 4, footR = 7;
    ASSERT_EQ(khy::canonicalBoneName(m.bones[static_cast<size_t>(footL)].name), "foot_l");
    ASSERT_EQ(khy::canonicalBoneName(m.bones[static_cast<size_t>(footR)].name), "foot_r");
    const glm::vec3 facing(0.0f, 0.0f, 1.0f);
    khy::leanFromFeet(m, pose, facing, glm::mat4(1.0f), 0.0f);
    EXPECT_NEAR(glm::length(pos(m, pose, shoulder) - glm::vec3(0.0f, 1.45f, 0.0f)), 0.0f, 1e-5f);
    khy::leanFromFeet(m, pose, facing, glm::mat4(1.0f), 20.0f);
    const float th = glm::radians(20.0f);
    const glm::vec3 s = pos(m, pose, shoulder);
    EXPECT_NEAR(s.z, 1.45f * std::sin(th), 1e-4f);         // forward, the way it faces
    EXPECT_NEAR(s.y, 1.45f * std::cos(th), 1e-4f);
    EXPECT_NEAR(s.x, 0.0f, 1e-4f);
    const glm::vec3 p = pos(m, pose, 1);
    EXPECT_NEAR(p.z, 0.9f * std::sin(th), 1e-4f);          // the pelvis turned about the ankles too
    const std::vector<glm::mat4> world = khy::poseToModel(m, pose);
    for (int f : { footL, footR }) {
        const glm::mat3 r(world[static_cast<size_t>(f)]);
        EXPECT_NEAR(r[1].y, 1.0f, 1e-4f) << "the sole keeps its turn";
        EXPECT_NEAR(r[2].z, 1.0f, 1e-4f);
    }

    // The reach: the right for facing +Z is -X.
    const glm::vec3 right = glm::normalize(glm::cross(facing, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 ankles(0.0f), upright(0.0f, 1.45f, 0.0f), grip(0.0f, 1.75f, 1.0f);
    const float d = khy::leanToReach(ankles, upright, grip, 0.6f, right, 45.0f);
    const auto gapAt = [&](float deg) { return glm::length(grip - glm::angleAxis(glm::radians(deg), -right) * upright); };
    EXPECT_GT(d, 15.0f);
    EXPECT_LT(d, 30.0f);
    EXPECT_LE(gapAt(d), 0.6f + 1e-4f);
    EXPECT_GT(gapAt(d - 0.25f), 0.6f);
    EXPECT_EQ(khy::leanToReach(ankles, upright, glm::vec3(0.0f, 1.6f, 0.3f), 0.6f, right, 45.0f), 0.0f); // in reach
    const float most = khy::leanToReach(ankles, upright, glm::vec3(0.0f, 1.75f, 3.0f), 0.6f, right, 25.0f);
    EXPECT_NEAR(most, 25.0f, 1e-4f);                                                                          // nearest it can
}
