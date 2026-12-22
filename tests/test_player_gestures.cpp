// The starter player's procedural actions (games/template/animation/PlayerGestures.h,
// task 122): squeeze between close walls, balance on a wall top, lean into a
// slope, reach for a point, pick something up. On the engine's own mannequin
// (assets/animations/UAL1_Standard.fbx, in the repository), against a
// made-up world seen through the ray function.

#include "PlayerGestures.h"
#include "TimingBudget.h"

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/CharacterIk.h"
#include "khy/Equipment.h"
#include "khy/MotionLimits.h"
#include "khy/ModelAsset.h"
#include "khy/ProceduralAnim.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <utility>

namespace {

using starter::Gestures;

struct Body {
    khy::ModelData rig;
    std::unique_ptr<khy::AnimationSet> set;
    khy::Pose clip;      // the walk's first frame (or the rest pose)
    glm::mat4 toWorld{1.0f};
    bool ok = false;
};

Body& mannequin() {
    static Body b = [] {
        Body m;
        const std::filesystem::path f = std::filesystem::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
        if (!std::filesystem::exists(f)) return m;
        m.rig = khy::loadModel(f.string());
        m.set = std::make_unique<khy::AnimationSet>(m.rig);
        m.clip = m.set->restPose();
        const int walk = m.set->find("Walk_Loop");
        if (walk >= 0) {
            khy::Animator a(*m.set);
            a.play(a.addClipState("walk", walk), 0.0f);
            a.update(0.1f);
            m.clip = a.pose();
        }
        // Facing -Z (the way PlayerBody turns it).
        const glm::vec3 fwd = khy::modelForward(m.rig);
        const float yaw = 180.0f - glm::degrees(std::atan2(fwd.x, fwd.z));
        m.toWorld = glm::rotate(glm::mat4(1.0f), glm::radians(yaw), glm::vec3(0, 1, 0));
        m.ok = !m.rig.bones.empty();
        return m;
    }();
    return b;
}

int boneOf(const khy::ModelData& rig, const char* canonical) {
    for (size_t i = 0; i < rig.bones.size(); ++i)
        if (khy::canonicalBoneName(rig.bones[i].name) == canonical) return static_cast<int>(i);
    return -1;
}

glm::vec3 worldOf(const Body& b, const khy::Pose& pose, int bone) {
    const std::vector<glm::mat4> w = khy::poseToModel(b.rig, pose);
    return glm::vec3(b.toWorld * w[static_cast<size_t>(bone)][3]);
}

// A flat floor at y = 0 with optional walls at x = -wall and x = +wall.
Gestures::RayQuery corridor(float wall) {
    return [wall](const glm::vec3& from, const glm::vec3& dir, float length) {
        Gestures::Ray r;
        if (dir.y < -0.5f) { // down to the floor
            if (from.y >= 0.0f && from.y <= length) {
                r.hit = true;
                r.point = glm::vec3(from.x, 0.0f, from.z);
                r.distance = from.y;
            }
            return r;
        }
        if (wall > 0.0f && std::abs(dir.x) > 0.5f) {
            const float face = dir.x > 0.0f ? wall : -wall;
            const float d = (face - from.x) / dir.x;
            if (d >= 0.0f && d <= length) {
                r.hit = true;
                r.distance = d;
                r.point = from + dir * d;
                r.normal = glm::vec3(-glm::sign(dir.x), 0.0f, 0.0f);
            }
        }
        return r;
    };
}

// Runs the layer for `seconds` at 60 Hz; returns the last pose (before CharacterIk).
khy::Pose run(Gestures& g, khy::CharacterIk& ik, const Gestures::RayQuery& ray, float seconds, float speed = 1.4f, bool solveIk = true) {
    Body& b = mannequin();
    khy::Pose pose = b.clip;
    const int frames = static_cast<int>(seconds * 60.0f);
    auto ground = [](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        hit = glm::vec3(from.x, 0.0f, from.z);
        normal = glm::vec3(0, 1, 0);
        return true;
    };
    for (int i = 0; i < frames; ++i) {
        pose = b.clip;
        g.apply(b.rig, pose, b.toWorld, glm::vec3(0, 0, -1), speed, true, false, ik, ray, 1.0f / 60.0f);
        if (solveIk) {
            khy::Pose solved = pose;
            ik.apply(b.rig, solved, b.toWorld, ground, glm::vec3(0, 0, -speed), 1.0f / 60.0f);
            if (i == frames - 1) return solved;
        }
    }
    return pose;
}

} // namespace

TEST(PlayerGestures, FindsTheMannequinsBones) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    EXPECT_TRUE(Gestures(b.rig).valid());
}

TEST(PlayerGestures, ShouldersTurnAndArmsTuckBetweenCloseWalls) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    khy::CharacterIk ikOpen(b.rig, &b.rig), ikTight(b.rig, &b.rig);
    Gestures open(b.rig), tight(b.rig);
    const khy::Pose a = run(open, ikOpen, corridor(0.0f), 1.5f);
    const khy::Pose t = run(tight, ikTight, corridor(0.38f), 1.5f);
    EXPECT_LT(open.state().squeeze, 0.01f);
    EXPECT_GT(tight.state().squeeze, 0.85f) << "0.76 m between the walls";
    // The shoulders' line turns toward the way it walks (-Z): measured on the upper arms.
    const int l = boneOf(b.rig, "upperarm_l"), r = boneOf(b.rig, "upperarm_r");
    auto across = [&](const khy::Pose& p) {
        const glm::vec3 d = worldOf(b, p, r) - worldOf(b, p, l);
        return std::abs(d.x) / std::max(1e-4f, glm::length(glm::vec2(d.x, d.z)));
    };
    EXPECT_GT(across(a), 0.9f) << "square to the path in the open";
    EXPECT_LT(across(t), 0.75f) << "turned sideways between the walls";
    // Both hands within the walls (0.38 m either side), with a little room for the fingers.
    const int hl = boneOf(b.rig, "hand_l"), hr = boneOf(b.rig, "hand_r");
    EXPECT_LT(std::abs(worldOf(b, t, hl).x), 0.36f);
    EXPECT_LT(std::abs(worldOf(b, t, hr).x), 0.36f);
}

TEST(PlayerGestures, ArmsGoOutOnANarrowWallTop) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    // A wall top 0.34 m wide, 1 m above the ground on either side.
    Gestures::RayQuery wallTop = [](const glm::vec3& from, const glm::vec3& dir, float length) {
        Gestures::Ray r;
        if (dir.y < -0.5f) {
            const float top = std::abs(from.x) <= 0.17f ? 0.0f : -1.0f;
            if (from.y - top <= length) {
                r.hit = true;
                r.point = glm::vec3(from.x, top, from.z);
                r.distance = from.y - top;
            }
        }
        return r;
    };
    khy::CharacterIk ik(b.rig, &b.rig), ikFlat(b.rig, &b.rig);
    Gestures g(b.rig), flat(b.rig);
    const khy::Pose p = run(g, ik, wallTop, 2.5f);
    const khy::Pose f = run(flat, ikFlat, corridor(0.0f), 2.5f);
    EXPECT_GT(g.state().balance, 0.9f);
    EXPECT_LT(flat.state().balance, 0.01f);
    const int hl = boneOf(b.rig, "hand_l"), hr = boneOf(b.rig, "hand_r");
    const float spanWall = glm::distance(worldOf(b, p, hl), worldOf(b, p, hr));
    const float spanFlat = glm::distance(worldOf(b, f, hl), worldOf(b, f, hr));
    EXPECT_GT(spanWall, spanFlat + 0.4f) << "hands " << spanWall << " m apart on the wall, " << spanFlat << " m walking";
    EXPECT_GT(spanWall, 1.2f);
}

TEST(PlayerGestures, LeansIntoAHillGoingUp) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    // The ground rises 0.3 m a metre ahead (toward -Z): about 17 degrees.
    Gestures::RayQuery hill = [](const glm::vec3& from, const glm::vec3& dir, float length) {
        Gestures::Ray r;
        if (dir.y < -0.5f) {
            const float y = -from.z * 0.3f;
            if (from.y - y <= length && from.y >= y) {
                r.hit = true;
                r.point = glm::vec3(from.x, y, from.z);
                r.distance = from.y - y;
            }
        }
        return r;
    };
    khy::CharacterIk ik(b.rig, &b.rig);
    Gestures g(b.rig);
    run(g, ik, hill, 2.0f, 1.4f, false);
    EXPECT_NEAR(g.state().slope, glm::degrees(std::atan(0.3f)), 1.0f);
    EXPECT_NEAR(g.state().lean, std::min(g.settings().slopeMaxLean, g.state().slope * g.settings().slopeLean), 0.6f);
    // The chest goes forward of the hips.
    Gestures plain(b.rig);
    plain.settings().slope = false;
    khy::CharacterIk ik2(b.rig, &b.rig);
    const khy::Pose leaning = run(g, ik, hill, 0.1f, 1.4f, false);
    const khy::Pose upright = run(plain, ik2, hill, 0.1f, 1.4f, false);
    const int neck = boneOf(b.rig, "neck_01");
    ASSERT_GE(neck, 0);
    // About 8 degrees shared over the three spine bones: the neck goes some 4 cm forward.
    EXPECT_LT(worldOf(b, leaning, neck).z, worldOf(b, upright, neck).z - 0.03f) << "the neck further ahead (-Z)";
}

// G879: going down the body leans back by slopeDownShare of the lean going up (was a fixed half in the code).
TEST(PlayerGestures, GoingDownLeansBackByTheDownShare) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    // The ground falls 0.3 m a metre ahead (toward -Z): about 17 degrees down.
    Gestures::RayQuery down = [](const glm::vec3& from, const glm::vec3& dir, float length) {
        Gestures::Ray r;
        if (dir.y < -0.5f) {
            const float y = from.z * 0.3f;
            if (from.y - y <= length && from.y >= y) {
                r.hit = true;
                r.point = glm::vec3(from.x, y, from.z);
                r.distance = from.y - y;
            }
        }
        return r;
    };
    auto leanWith = [&](float share) {
        khy::CharacterIk ik(b.rig, &b.rig);
        Gestures g(b.rig);
        g.settings().slopeDownShare = share;
        run(g, ik, down, 2.0f, 1.4f, false);
        return g.state().lean;
    };
    const float half = leanWith(Gestures::Settings{}.slopeDownShare), full = leanWith(1.0f), none = leanWith(0.0f);
    EXPECT_LT(half, -1.0f) << "leans back going down";
    EXPECT_NEAR(full, 2.0f * half, 0.6f);
    EXPECT_NEAR(none, 0.0f, 0.3f);
}

TEST(PlayerGestures, ReachPutsTheHandOnThePoint) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    khy::CharacterIk ik(b.rig, &b.rig);
    Gestures g(b.rig);
    const glm::vec3 bell(0.3f, 1.95f, -0.35f);
    ASSERT_TRUE(g.reach(bell, -1, 1.0f));
    const khy::Pose p = run(g, ik, corridor(0.0f), 0.9f, 0.0f);
    EXPECT_GT(g.state().reach, 0.99f);
    const int hr = boneOf(b.rig, "hand_r");
    EXPECT_LT(glm::distance(worldOf(b, p, hr), bell), 0.15f) << "the right hand (the bell is on its side)";
    // And back again afterwards.
    run(g, ik, corridor(0.0f), 1.5f, 0.0f);
    EXPECT_LT(g.state().reach, 0.01f);
}

// G516 (KD's trailer drawbar): both hands on a bar in front, two reaches in one frame. With one reach slot the right
// hand's call took the left one's place and the left hand hung by the hip.
TEST(PlayerGestures, TwoReachesInAFramePutBothHandsOnTheBar) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    khy::CharacterIk ik(b.rig, &b.rig);
    Gestures g(b.rig);
    const glm::vec3 left(-0.2f, 0.95f, -0.45f), right(0.2f, 0.95f, -0.45f);
    ASSERT_TRUE(g.reach(left, 0, 1.0f));
    ASSERT_TRUE(g.reach(right, 1, 1.0f));
    const khy::Pose p = run(g, ik, corridor(0.0f), 0.9f, 0.0f);
    EXPECT_GT(g.state().reach, 0.99f);
    EXPECT_LT(glm::distance(worldOf(b, p, boneOf(b.rig, "hand_l")), left), 0.12f) << "the left hand on the bar";
    EXPECT_LT(glm::distance(worldOf(b, p, boneOf(b.rig, "hand_r")), right), 0.12f) << "the right hand on the bar";
    // A reach with no hand named still goes on in its own slot: the same call again moves the same hand.
    Gestures one(b.rig);
    ASSERT_TRUE(one.reach(glm::vec3(0.3f, 1.6f, -0.4f), -1, 1.0f));
    run(one, ik, corridor(0.0f), 0.3f, 0.0f);
    ASSERT_TRUE(one.reach(glm::vec3(0.35f, 1.5f, -0.4f), -1, 1.0f));
    const khy::Pose q = run(one, ik, corridor(0.0f), 0.6f, 0.0f);
    EXPECT_LT(glm::distance(worldOf(b, q, boneOf(b.rig, "hand_r")), glm::vec3(0.35f, 1.5f, -0.4f)), 0.15f);
    EXPECT_GT(glm::distance(worldOf(b, q, boneOf(b.rig, "hand_l")), glm::vec3(0.3f, 1.6f, -0.4f)), 0.3f) << "the left hand stays down";
}

// G516 (BUILD 1bad4bd02: both hands 0.15-0.25 m short of KD's drawbar): a bar at hip height 0.55 m ahead is past the
// arms from upright shoulders (0.32 m short here); the back bends toward it (settings reachBend), then the knees dip,
// each frame by what the last one still fell short, and the hands get onto it. (r2 guessed the bend from a body model:
// 0.174 m off on kireserver.)
TEST(PlayerGestures, ALowBarAheadBendsTheBackAndTheHandsGetOnIt) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    const glm::vec3 left(-0.12f, 0.75f, -0.55f), right(0.12f, 0.75f, -0.55f);
    auto handsOff = [&](float bend, float* bow) {
        khy::CharacterIk ik(b.rig, &b.rig);
        Gestures g(b.rig);
        g.settings().reachBend = bend;
        EXPECT_TRUE(g.reach(left, 0, 1.0f, 1.0f));
        EXPECT_TRUE(g.reach(right, 1, 1.0f, 1.0f));
        const khy::Pose p = run(g, ik, corridor(0.0f), 0.9f, 0.0f);
        *bow = g.state().reachBow;
        return std::max(glm::distance(worldOf(b, p, boneOf(b.rig, "hand_l")), left), glm::distance(worldOf(b, p, boneOf(b.rig, "hand_r")), right));
    };
    float uprightBow = 0.0f, bentBow = 0.0f;
    const float upright = handsOff(0.0f, &uprightBow), bent = handsOff(35.0f, &bentBow);
    std::printf("[ low bar ] hands off: upright %.3f m, bending %.3f m (back %.1f deg)\n", double(upright), double(bent), double(bentBow));
    EXPECT_EQ(uprightBow, 0.0f);
    EXPECT_GT(bentBow, 5.0f) << "the back bends toward the bar";
    EXPECT_LT(bent, upright) << "closer than standing upright";
    EXPECT_LT(bent, 0.05f) << "both hands on the bar (the PC test wants 0.05)";
}

// G516 r6 (BUILD a8252948f: in the game the hands stayed 0.09-0.21 m off the bar while the gestures' own pose had them
// in reach: the body's IK after them stood the shoulders back up). The hands as drawn (reportHand) count: drawn short
// of the bar, the body never eases off its bend and dip (here both are at their limits, bend 35 and dip 0.3 m: r6b's
// deeper squat past them was taken out again, G516 round 7: the miss is forward, a squat does not close it); drawn on
// it, it holds.
TEST(PlayerGestures, ADrawnHandShortOfALowBarBendsFurther) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    const glm::vec3 left(-0.12f, 0.75f, -0.55f), right(0.12f, 0.75f, -0.55f);
    auto settle = [&](bool drawnShort) {
        khy::CharacterIk ik(b.rig, &b.rig);
        Gestures g(b.rig);
        g.settings().reachBend = 35.0f;
        EXPECT_TRUE(g.reach(left, 0, 1.0f, 1.0f));
        EXPECT_TRUE(g.reach(right, 1, 1.0f, 1.0f));
        run(g, ik, corridor(0.0f), 0.9f, 0.0f);
        // What the game drew: 0.15 m above each point (the shoulders stood back up), or on it.
        const glm::vec3 off = drawnShort ? glm::vec3(0.0f, 0.15f, 0.0f) : glm::vec3(0.0f);
        g.reportHand(0, left + off);
        g.reportHand(1, right + off);
        EXPECT_TRUE(g.reach(left, 0, 1.0f, 1.0f));
        EXPECT_TRUE(g.reach(right, 1, 1.0f, 1.0f));
        const float before = g.state().reachBow + 100.0f * g.state().reachDrop;
        run(g, ik, corridor(0.0f), 0.3f, 0.0f);
        return std::make_pair(before, g.state().reachBow + 100.0f * g.state().reachDrop);
    };
    const auto shortOf = settle(true), onIt = settle(false);
    EXPECT_GE(shortOf.second, shortOf.first - 0.5f) << "drawn short: never eases off";
    EXPECT_LE(onIt.second, onIt.first + 2.0f) << "drawn on the bar: holds";
}

// G242 (CB's slap): player.reach{palm = ...} lands the palm flat on a wall, not the knuckles or the hand's edge. Without
// the option the clip's wrist turn decides. Two walls: one ahead (the body faces -z: palm along -z) and one on the right
// (palm along +x), the hand at chest height.
TEST(PlayerGestures, ReachWithAPalmLaysTheHandFlatOnTheWall) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    const khy::HandRig hand = khy::makeHandRig(b.rig, false);
    ASSERT_TRUE(hand.valid());
    auto palmAngle = [&](const glm::vec3& point, const glm::vec3& into, bool withPalm, std::optional<glm::vec3> fingers = std::nullopt) {
        khy::CharacterIk ik(b.rig, &b.rig);
        Gestures g(b.rig);
        if (withPalm) { EXPECT_TRUE(g.reach(point, -1, 1.0f, 1.0f, into, fingers)); }
        else EXPECT_TRUE(g.reach(point, -1, 1.0f, 1.0f));
        const khy::Pose p = run(g, ik, corridor(0.0f), 0.9f, 0.0f);
        const std::vector<glm::mat4> w = khy::poseToModel(b.rig, p);
        const glm::mat3 r(b.toWorld * w[static_cast<size_t>(hand.hand)]);
        const glm::vec3 n = glm::normalize(r * hand.palmNormal);
        return glm::degrees(std::acos(std::clamp(glm::dot(n, into), -1.0f, 1.0f)));
    };
    struct Wall {
        const char* name;
        glm::vec3 point, into;
    };
    for (const Wall& wall : { Wall{ "ahead", glm::vec3(0.2f, 1.35f, -0.5f), glm::vec3(0.0f, 0.0f, -1.0f) },
                              Wall{ "right", glm::vec3(0.42f, 1.35f, -0.3f), glm::vec3(1.0f, 0.0f, 0.0f) } }) {
        const float flat = palmAngle(wall.point, wall.into, true), clip = palmAngle(wall.point, wall.into, false);
        std::printf("palm to the wall %s: %.1f deg with palm=, %.1f deg without\n", wall.name, double(flat), double(clip));
        // Ahead the palm lies flat (8 degrees; 45 before the fingers leaned up the wall). On the right the forearm's
        // range stops the turn short (27; 23 even with the fingers given): a person turns the body for that slap.
        EXPECT_LT(flat, wall.into.z < 0.0f ? 15.0f : 30.0f) << wall.name;
        EXPECT_GT(clip - flat, 15.0f) << wall.name << ": the option is what turns it";
    }
}

TEST(PlayerGestures, PickUpBendsDownGrabsOnceAndStandsUp) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    khy::CharacterIk ik(b.rig, &b.rig);
    Gestures g(b.rig);
    int grabs = 0;
    glm::vec3 handAtGrab(0.0f);
    const glm::vec3 lantern(0.2f, 0.12f, -0.35f);
    ASSERT_TRUE(g.pickUp(lantern, [&](const glm::vec3& hand) {
        ++grabs;
        handAtGrab = hand;
    }));
    EXPECT_FALSE(g.pickUp(lantern, nullptr)) << "one at a time";
    const int pelvis = boneOf(b.rig, "pelvis");
    const float standing = worldOf(b, b.clip, pelvis).y;
    const khy::Pose low = run(g, ik, corridor(0.0f), g.settings().pickBendSeconds - 0.05f, 0.0f);
    EXPECT_TRUE(g.state().locked);
    EXPECT_LT(worldOf(b, low, pelvis).y, standing - 0.25f) << "the knees bend";
    const int hr = boneOf(b.rig, "hand_r");
    EXPECT_LT(glm::distance(worldOf(b, low, hr), lantern), 0.25f) << "the hand down at it";
    run(g, ik, corridor(0.0f), 0.2f, 0.0f);
    EXPECT_EQ(grabs, 1);
    EXPECT_LT(glm::distance(handAtGrab, lantern), 0.1f);
    run(g, ik, corridor(0.0f), g.settings().pickRiseSeconds + 0.2f, 0.0f);
    EXPECT_EQ(grabs, 1);
    EXPECT_FALSE(g.state().picking);
    EXPECT_FALSE(g.state().locked);
}

TEST(PlayerGestures, EverythingOffLeavesTheClipAlone) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    Gestures g(b.rig);
    Gestures::Settings& s = g.settings();
    s.reach = s.pickUp = s.squeeze = s.balance = s.slope = s.wallTouch = s.look = false;
    khy::CharacterIk ik(b.rig, &b.rig);
    const khy::Pose p = run(g, ik, corridor(0.38f), 1.0f, 1.4f, false);
    ASSERT_EQ(p.size(), b.clip.size());
    float worst = 0.0f;
    for (size_t i = 0; i < p.size(); ++i) {
        worst = std::max(worst, glm::length(p[i].t - b.clip[i].t));
        worst = std::max(worst, 1.0f - std::abs(glm::dot(p[i].r, b.clip[i].r)));
    }
    EXPECT_LT(worst, 1e-5f);
    EXPECT_FALSE(g.reach(glm::vec3(0, 1.5f, -0.5f)));
}

// Task 122b: the hand takes the lantern by its handle and stays out of the
// lantern's body (Kees: "the hand is inside of the lantern"). The plain
// lantern of walk_demo (models/lantern.obj): a 14 cm box 22 cm tall, the
// handle loop to 32 cm; held at 92 % of its height, as the demo does.
// Through the whole bend, the grab and the rise, with the rate limits on,
// the hand's skin may press into the box by the squeeze (4 mm), no more.
TEST(PlayerGestures, TheHandTakesTheLanternByItsHandleNotThroughIt) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    const khy::Equipment hands(b.rig);
    ASSERT_TRUE(hands.valid());
    const glm::mat4 lanternWorld = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0.22f, 0.0f, -0.38f)), glm::radians(20.0f), glm::vec3(0, 1, 0));
    const glm::mat4 grip = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.92f * 0.32f, 0.0f));
    khy::ItemGrip g;
    g.frame = grip;
    g.radius = 0.012f;
    g.halfLength = 0.05f;
    khy::Equippable item;
    item.slots = khy::slotBit(khy::EquipSlot::RightHand);
    item.grips = { g };
    // Taken the way it is carried (upright, the palm facing in), as PlayerBody::handToTake does.
    const glm::vec3 up(0, 1, 0), z(-1, 0, 0); // the body faces -Z: its right is +X
    const glm::mat4 takeFrame(glm::vec4(glm::cross(up, z), 0.0f), glm::vec4(up, 0.0f), glm::vec4(z, 0.0f), lanternWorld[3]);
    const glm::mat4 handWorld = b.toWorld * hands.handFor(1, item, 0, glm::inverse(b.toWorld) * takeFrame);
    // The body under the handle: up to 5 cm under the grip.
    const float top = 0.92f * 0.32f - 0.05f;
    const glm::mat4 box = lanternWorld * glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, top * 0.5f, 0.0f));
    const glm::vec3 half(0.07f, top * 0.5f, 0.07f);

    auto ground = [](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        hit = glm::vec3(from.x, 0.0f, from.z);
        normal = glm::vec3(0, 1, 0);
        return true;
    };
    struct Result { float worst = 0.0f, gap = -1.0f; int grabs = 0; };
    auto pick = [&](bool withGrip) {
        Result r;
        khy::CharacterIk ik(b.rig, &b.rig);
        khy::PoseRateLimiter limits(b.rig);
        Gestures gest(b.rig);
        Gestures::Grab take;
        take.hand = glm::vec3(handWorld[3]);
        glm::mat3 rm(handWorld);
        for (int k = 0; k < 3; ++k) rm[k] = glm::normalize(rm[k]);
        take.rotation = glm::normalize(glm::quat_cast(rm));
        take.box = box;
        take.boxHalf = half;
        const glm::vec3 at(lanternWorld[3]);
        auto onGrab = [&](const glm::vec3&) { ++r.grabs; };
        EXPECT_TRUE(withGrip ? gest.pickUp(at + glm::vec3(0, 0.12f, 0), take, onGrab) : gest.pickUp(at + glm::vec3(0, 0.12f, 0), onGrab));
        const int hr = boneOf(b.rig, "hand_r");
        for (int i = 0; i < 180 && (gest.state().picking || i < 2); ++i) {
            khy::Pose pose = b.clip;
            gest.apply(b.rig, pose, b.toWorld, glm::vec3(0, 0, -1), 0.0f, true, false, ik, corridor(0.0f), 1.0f / 60.0f);
            ik.apply(b.rig, pose, b.toWorld, ground, glm::vec3(0.0f), 1.0f / 60.0f);
            limits.setActive(!gest.state().handOnContact); // as PlayerBody::pose
            limits.apply(b.clip, pose, 1.0f / 60.0f);
            if (ik.guardHands(b.rig, pose, b.toWorld) > 0.0f) limits.track(b.clip, pose);
            gest.reportHand(1, worldOf(b, pose, hr));
            if (r.grabs == 0) r.worst = std::max(r.worst, ik.handDepth(b.rig, pose, b.toWorld, khy::CharacterIk::Right, box, half));
            if (std::getenv("KHY_DBG_PICK") && withGrip)
                std::printf("f%d crouch %.2f grabs %d gap %.3f depth %.4f hand %.3f %.3f %.3f target %.3f %.3f %.3f lag %.1f\n", i, double(gest.state().crouch), r.grabs,
                            double(glm::distance(worldOf(b, pose, hr), take.hand)), double(ik.handDepth(b.rig, pose, b.toWorld, khy::CharacterIk::Right, box, half)),
                            double(worldOf(b, pose, hr).x), double(worldOf(b, pose, hr).y), double(worldOf(b, pose, hr).z), double(take.hand.x), double(take.hand.y), double(take.hand.z),
                            double(limits.stats().worstLagDeg));
        }
        r.gap = gest.grabGap();
        return r;
    };
    const Result before = pick(false), after = pick(true);
    std::printf("lantern pick-up: the hand's skin %.1f mm inside the lantern sent to its middle (before), %.1f mm by the handle; "
                "%.1f cm from the grip when it took it\n",
                double(before.worst * 1000.0f), double(after.worst * 1000.0f), double(after.gap * 100.0f));
    EXPECT_EQ(after.grabs, 1);
    EXPECT_GT(before.worst, 0.02f) << "the old pick-up went into it";
    EXPECT_LT(after.worst, 0.006f) << "a few mm at most";
    EXPECT_GE(after.gap, 0.0f);
    EXPECT_LT(after.gap, 0.03f) << "the hand on the grip when it takes it";
}

// What the layer costs a frame on the CPU (printed; the budget is 16.7 ms for everything).
TEST(PlayerGestures, CostPerFrame) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    khy::CharacterIk ik(b.rig, &b.rig);
    Gestures g(b.rig);
    const Gestures::RayQuery ray = corridor(0.4f);
    run(g, ik, ray, 0.5f, 1.4f, false); // warm up
    const int frames = 600;
    khy::Pose pose = b.clip;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; ++i) {
        pose = b.clip;
        g.apply(b.rig, pose, b.toWorld, glm::vec3(0, 0, -1), 1.4f, true, false, ik, ray, 1.0f / 60.0f);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / frames;
    std::printf("PlayerGestures: %.3f ms a frame (squeezing, 66 bones)\n", ms);
    // 1 ms was the limit of every build, and an unoptimised one took 0.85 ms on GitHub's machine: the coverage build is slower still.
    EXPECT_LT(ms, khy_test::timingLimitMs(0.5) * khy_test::machineSlownessNow(khy_test::kReferenceLoopMs));
}

// Task 122d (Kees: "when picking something up, mostly you look at it ...
// a dot representing their centre of view, and the forward vector of that
// dot pointing towards the object"): khy::Gaze turns the neck and the
// head until the view from between the eyes points at what
// the action is for (Gestures::focus). At the bottom of a pick-up the view
// is on the lantern; with nothing to look at the clip's own look comes back.
TEST(PlayerGestures, TheEyesGoToWhatThePickUpIsFor) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    const glm::vec3 lantern(0.2f, 0.12f, -0.35f);
    const glm::mat4 toModel = glm::inverse(b.toWorld);
    const glm::vec3 target(toModel * glm::vec4(lantern, 1.0f));
    auto angleTo = [&](const khy::Gaze& gaze, const khy::Pose& p) {
        glm::vec3 eye, view;
        gaze.view(b.rig, p, eye, view);
        return glm::degrees(std::acos(glm::clamp(glm::dot(view, glm::normalize(target - eye)), -1.0f, 1.0f)));
    };
    khy::Gaze gaze(b.rig);
    ASSERT_TRUE(gaze.valid());
    // The old head turn (Gestures' own LookAt, added to the clip) and the gaze, at the bottom of the bend.
    float before = 0.0f, after = 0.0f, worstTurn = 0.0f;
    for (int pass = 0; pass < 2; ++pass) {
        const bool useGaze = pass == 1;
        khy::CharacterIk ik(b.rig, &b.rig);
        Gestures g(b.rig);
        g.settings().headLayer = !useGaze;
        gaze.reset();
        ASSERT_TRUE(g.pickUp(lantern, nullptr));
        const int frames = static_cast<int>((g.settings().pickBendSeconds - 0.05f) * 60.0f);
        glm::vec3 lastView(0.0f);
        for (int i = 0; i < frames; ++i) {
            khy::Pose pose = b.clip;
            g.apply(b.rig, pose, b.toWorld, glm::vec3(0, 0, -1), 0.0f, true, false, ik, corridor(0.0f), 1.0f / 60.0f);
            ASSERT_TRUE(g.focus().has_value());
            if (useGaze) {
                gaze.apply(b.rig, pose, &target, 1.0f / 60.0f);
                glm::vec3 eye, view;
                gaze.view(b.rig, pose, eye, view);
                if (i > 0) worstTurn = std::max(worstTurn, glm::degrees(std::acos(glm::clamp(glm::dot(view, lastView), -1.0f, 1.0f))) * 60.0f);
                lastView = view;
            }
            if (i == frames - 1) (useGaze ? after : before) = angleTo(gaze, pose);
        }
    }
    std::printf("[ gaze ] at the bottom of the pick-up the view is %.1f deg off the lantern with the old head turn, %.1f deg with the gaze; "
                "fastest view turn %.0f deg/s\n", double(before), double(after), double(worstTurn));
    EXPECT_LT(after, 8.0f) << "the eyes on the lantern";
    EXPECT_LT(after, before) << "better than the old head turn";
    EXPECT_LT(worstTurn, gaze.settings().maxTurnRate + 120.0f) << "no faster than a head turns (plus the clip's own motion)";

    // Nothing to look at: back to the clip's look within a second.
    khy::Pose pose = b.clip;
    for (int i = 0; i < 60; ++i) {
        pose = b.clip;
        gaze.apply(b.rig, pose, nullptr, 1.0f / 60.0f);
    }
    glm::vec3 e0, v0, e1, v1;
    gaze.view(b.rig, b.clip, e0, v0);
    gaze.view(b.rig, pose, e1, v1);
    EXPECT_LT(glm::degrees(std::acos(glm::clamp(glm::dot(v0, v1), -1.0f, 1.0f))), 2.0f) << "the clip's own look again";
}

// A target behind the body: the head stops at its limit, it does not twist round.
TEST(PlayerGestures, TheGazeStaysInsideAHeadsTurn) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    khy::Gaze gaze(b.rig);
    const glm::vec3 fwd = khy::modelForward(b.rig);
    const glm::vec3 behind = glm::vec3(0.0f, 1.6f, 0.0f) - fwd * 2.0f + glm::vec3(fwd.z, 0.0f, -fwd.x) * 0.3f;
    khy::Pose pose = b.clip;
    for (int i = 0; i < 120; ++i) {
        pose = b.clip;
        gaze.apply(b.rig, pose, &behind, 1.0f / 60.0f);
    }
    glm::vec3 eye, view;
    gaze.view(b.rig, pose, eye, view);
    const float yaw = glm::degrees(std::acos(glm::clamp(glm::dot(glm::normalize(glm::vec3(view.x, 0.0f, view.z)), glm::normalize(glm::vec3(fwd.x, 0.0f, fwd.z))), -1.0f, 1.0f)));
    std::printf("[ gaze ] a target behind: the view turns %.0f deg (limit %.0f)\n", double(yaw), double(gaze.settings().maxYaw));
    EXPECT_LT(yaw, gaze.settings().maxYaw + 12.0f);
    EXPECT_GT(yaw, 45.0f) << "it does turn toward it";
}

// Task 207: a wall right ahead (z = -0.55, the body facing -Z): the free hands go flat on it at shoulder height.
TEST(PlayerGestures, AWallAheadTakesTheFreeHandsFlatOnIt) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    const float wallZ = -0.55f;
    const Gestures::RayQuery ahead = [wallZ](const glm::vec3& from, const glm::vec3& dir, float length) {
        Gestures::Ray r;
        if (dir.y < -0.5f) {
            if (from.y >= 0.0f && from.y <= length) {
                r.hit = true;
                r.point = glm::vec3(from.x, 0.0f, from.z);
                r.distance = from.y;
            }
            return r;
        }
        if (dir.z < -0.1f) {
            const float d = (wallZ - from.z) / dir.z;
            if (d >= 0.0f && d <= length) {
                r.hit = true;
                r.distance = d;
                r.point = from + dir * d;
                r.normal = glm::vec3(0.0f, 0.0f, 1.0f);
            }
        }
        return r;
    };
    const int hand[2] = { boneOf(b.rig, "hand_l"), boneOf(b.rig, "hand_r") };
    ASSERT_GE(hand[0], 0);
    ASSERT_GE(hand[1], 0);
    // Runs a second standing still, the right hand holding something or not; the gesture state and the solved pose.
    auto stand = [&](bool push, bool heldRight, Gestures::State& state) {
        khy::CharacterIk ik(b.rig, &b.rig);
        Gestures g(b.rig);
        g.settings().wallPush = push;
        khy::Pose solved = b.clip;
        auto ground = [](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
            hit = glm::vec3(from.x, 0.0f, from.z);
            normal = glm::vec3(0, 1, 0);
            return true;
        };
        for (int i = 0; i < 60; ++i) {
            khy::Pose pose = b.clip;
            g.apply(b.rig, pose, b.toWorld, glm::vec3(0, 0, -1), 0.0f, true, heldRight, ik, ahead, 1.0f / 60.0f);
            solved = pose;
            ik.apply(b.rig, solved, b.toWorld, ground, glm::vec3(0.0f), 1.0f / 60.0f);
        }
        state = g.state();
        return solved;
    };
    Gestures::State off, both, one;
    stand(false, false, off);
    EXPECT_LT(off.wallPush[0] + off.wallPush[1], 0.01f) << "off by default";
    const khy::Pose p = stand(true, false, both);
    EXPECT_GT(both.wallPush[0], 0.9f);
    EXPECT_GT(both.wallPush[1], 0.9f);
    const glm::vec3 shoulderL = worldOf(b, b.clip, boneOf(b.rig, "upperarm_l"));
    for (int i = 0; i < 2; ++i) {
        const glm::vec3 h = worldOf(b, p, hand[i]);
        std::printf("hand %d on the wall ahead: z %.3f (wall %.2f), y %.2f (shoulder %.2f), x %.2f\n", i, double(h.z), double(wallZ), double(h.y), double(shoulderL.y), double(h.x));
        EXPECT_GT(h.z, wallZ - 0.01f) << i << ": not into the wall";
        EXPECT_LT(h.z, wallZ + 0.15f) << i << ": on it, not short of it";
        EXPECT_NEAR(h.y, shoulderL.y, 0.2f) << i;
    }
    EXPECT_LT(worldOf(b, p, hand[0]).x, worldOf(b, p, hand[1]).x) << "the left hand on the left";
    // Holding something in the right hand: only the left goes to the wall.
    stand(true, true, one);
    EXPECT_GT(one.wallPush[0], 0.9f);
    EXPECT_LT(one.wallPush[1], 0.01f);
}
