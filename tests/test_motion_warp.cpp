#include "kke/MotionWarp.h"

#include "kke/AnimRig.h"
#include "kke/Animator.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using kke::MotionWarp;
using kke::WarpTarget;
using kke::WarpTrack;

namespace {

// A vault made in place: 0.8 s, the body rises 0.8 m and comes back down,
// no forward travel (like the Universal Animation Library 2 SafetyVault).
std::shared_ptr<WarpTrack> vaultTrack() {
    auto t = std::make_shared<WarpTrack>();
    t->clip = "Vault_Test";
    t->sampleRate = 30.0f;
    for (int i = 0; i <= 24; ++i) {
        const float u = static_cast<float>(i) / 24.0f;
        t->path.emplace_back(0.0f, 0.8f * std::sin(glm::pi<float>() * u), 0.0f);
    }
    t->windows = { { "frontLedge", 0.0f, 0.2f }, { "backLedge", 0.2f, 0.55f }, { "backFloor", 0.55f, 0.8f } };
    return t;
}

// Yaw 0 faces -Z: forward is -z, right is +x.
std::vector<WarpTarget> fenceTargets(float front, float back, float floor, float floorY = 0.0f) {
    return { { "frontLedge", glm::vec3(0, 0, -front), kke::WarpRight | kke::WarpForward },
             { "backLedge", glm::vec3(0, 0, -back), kke::WarpRight | kke::WarpForward },
             { "backFloor", glm::vec3(0, floorY, -floor), kke::WarpAll } };
}

} // namespace

TEST(MotionWarp, TrackSamplesAndRoundTripsJson) {
    const auto t = vaultTrack();
    EXPECT_NEAR(t->duration(), 0.8f, 1e-5f);
    EXPECT_NEAR(t->at(0.4f).y, 0.8f, 1e-4f);
    EXPECT_NEAR(t->at(99.0f).y, t->path.back().y, 1e-6f); // clamped
    EXPECT_NEAR(t->peak(), 0.8f, 1e-4f);
    ASSERT_NE(t->window("backLedge"), nullptr);
    EXPECT_EQ(t->window("nope"), nullptr);
    WarpTrack copy;
    std::string err;
    ASSERT_TRUE(copy.fromJson(t->toJson(), &err)) << err;
    EXPECT_EQ(copy.clip, "Vault_Test");
    ASSERT_EQ(copy.path.size(), t->path.size());
    ASSERT_EQ(copy.windows.size(), 3u);
    EXPECT_EQ(copy.windows[1].target, "backLedge");
    EXPECT_NEAR(copy.windows[2].end, 0.8f, 1e-5f);
    // A typo is an error, and the track stays as it was.
    EXPECT_FALSE(copy.fromJson(R"({"windws": []})", &err));
    EXPECT_NE(err.find("windws"), std::string::npos);
    EXPECT_FALSE(copy.fromJson(R"({"windows": [{"target": "a", "start": 0.5, "end": 0.1}]})", &err));
    EXPECT_EQ(copy.windows.size(), 3u);
}

// The point of warping: the body is exactly on each target when its window
// ends, whatever the distances, and starts exactly where it is.
TEST(MotionWarp, LandsOnEveryTargetAtTheEndOfItsWindow) {
    const auto t = vaultTrack();
    for (float run : { 0.6f, 1.2f, 2.0f }) {
        for (float depth : { 0.1f, 0.8f }) {
            MotionWarp w;
            const glm::vec3 start(3.0f, 1.0f, 5.0f);
            std::vector<WarpTarget> targets = fenceTargets(run, run + depth + 0.6f, run + depth + 1.5f, -0.3f);
            for (WarpTarget& x : targets) x.position += start;
            w.start(t, start, 0.0f, targets);
            EXPECT_NEAR(glm::length(w.at(0.0f) - start), 0.0f, 1e-5f);
            EXPECT_NEAR(w.at(0.2f).z, start.z - run, 1e-4f);
            EXPECT_NEAR(w.at(0.55f).z, start.z - (run + depth + 0.6f), 1e-4f);
            const glm::vec3 end = w.at(0.8f);
            EXPECT_NEAR(glm::length(end - targets[2].position), 0.0f, 1e-4f);
            EXPECT_NEAR(w.at(0.8f).x, start.x, 1e-5f); // nothing sideways
        }
    }
}

// Forward only ever goes forward (no overshoot past a target and back),
// and the height is the clip's own until the floor target pulls it.
TEST(MotionWarp, ForwardNeverGoesBackAndHeightKeepsTheClipsShape) {
    const auto t = vaultTrack();
    MotionWarp w;
    w.start(t, glm::vec3(0.0f), 0.0f, fenceTargets(0.5f, 2.0f, 2.3f));
    float last = 1.0f;
    for (int i = 0; i <= 80; ++i) {
        const float z = w.at(0.01f * static_cast<float>(i)).z;
        EXPECT_LE(z, last + 1e-5f) << "at " << 0.01f * static_cast<float>(i);
        last = z;
    }
    // Up is pinned only at the floor (same height as the start): the arc is the clip's.
    EXPECT_NEAR(w.at(0.4f).y, 0.8f, 1e-4f);
    EXPECT_NEAR(w.at(0.2f).y, t->at(0.2f).y, 1e-4f);
}

TEST(MotionWarp, HeightScaleFitsALowerFence) {
    const auto t = vaultTrack();
    MotionWarp w;
    w.start(t, glm::vec3(0.0f), 0.0f, fenceTargets(0.5f, 1.4f, 2.0f), 0.5f);
    EXPECT_NEAR(w.at(0.4f).y, 0.4f, 1e-4f);
    EXPECT_NEAR(w.heightScale(), 0.5f, 1e-6f);
}

TEST(MotionWarp, TurnsWithTheYawAndSkipsTheStart) {
    const auto t = vaultTrack();
    MotionWarp w;
    // Facing +X (yaw 90): a target 2 m along +X is 2 m forward.
    w.start(t, glm::vec3(0.0f), 90.0f, { { "backFloor", glm::vec3(2.0f, 0.0f, 0.0f), kke::WarpAll } }, 1.0f, 0.4f);
    EXPECT_NEAR(w.startTime(), 0.4f, 1e-6f);
    EXPECT_NEAR(glm::length(w.at(0.4f)), 0.0f, 1e-5f); // the body is where it is, mid-clip
    EXPECT_NEAR(glm::length(w.at(0.8f) - glm::vec3(2.0f, 0.0f, 0.0f)), 0.0f, 1e-4f);
    EXPECT_NEAR(w.at(0.6f).z, 0.0f, 1e-5f);
    // No targets: the clip's own path, from the start.
    MotionWarp free;
    free.start(t, glm::vec3(1.0f, 0.0f, 0.0f), 0.0f, {});
    EXPECT_NEAR(free.at(0.4f).y, 0.8f, 1e-4f);
    EXPECT_NEAR(free.at(0.4f).x, 1.0f, 1e-6f);
}

TEST(MotionWarp, FindsVaultWindowsFromThePath) {
    auto t = vaultTrack();
    t->windows.clear();
    ASSERT_TRUE(kke::findVaultWindows(*t));
    ASSERT_EQ(t->windows.size(), 3u);
    EXPECT_EQ(t->windows[0].target, "frontLedge");
    EXPECT_EQ(t->windows[2].target, "backFloor");
    // Halfway up at u = 1/6 of 0.8 s, halfway down at 5/6, down at the end.
    EXPECT_NEAR(t->windows[0].end, 0.8f / 6.0f, 0.04f);
    EXPECT_NEAR(t->windows[1].end, 0.8f * 5.0f / 6.0f, 0.04f);
    EXPECT_NEAR(t->windows[2].end, 0.8f, 0.04f);
    // A path that only rises is no vault.
    WarpTrack climb;
    for (int i = 0; i <= 20; ++i) climb.path.emplace_back(0.0f, 0.1f * static_cast<float>(i), 0.0f);
    EXPECT_FALSE(kke::findVaultWindows(climb));
    EXPECT_TRUE(climb.windows.empty());
}

// From a clip: root -> pelvis, the pelvis rises and falls, one hand stays
// on the fence (1.1 m) while the other swings: the obstacle height is the planted hand's.
TEST(MotionWarp, BakesATrackAndTheObstacleHeightFromAClip) {
    kke::ModelData m;
    auto bone = [&](const char* name, int parent, glm::vec3 at) {
        kke::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        m.bones.push_back(b);
    };
    bone("root", -1, glm::vec3(0.0f));
    bone("pelvis", 0, glm::vec3(0, 0.9f, 0));
    bone("thigh_l", 1, glm::vec3(0.1f, 0, 0));
    bone("thigh_r", 1, glm::vec3(-0.1f, 0, 0));
    bone("hand_l", 0, glm::vec3(0.3f, 1.15f, 0));
    bone("hand_r", 0, glm::vec3(-0.3f, 1.0f, 0));
    kke::ModelAnimation a;
    a.name = "Vault_Clip";
    a.sampleRate = 30.0f;
    a.duration = 0.8f;
    for (int f = 0; f <= 24; ++f) {
        const float u = static_cast<float>(f) / 24.0f;
        const float lift = 0.7f * std::sin(glm::pi<float>() * u);
        a.frames.push_back({ glm::mat4(1.0f), glm::translate(glm::mat4(1.0f), glm::vec3(0, 0.9f + lift, 0)), m.bones[2].localRest, m.bones[3].localRest,
                             m.bones[4].localRest, glm::translate(glm::mat4(1.0f), glm::vec3(-0.3f, 1.0f + 1.2f * lift, 0)) });
    }
    m.animations.push_back(a);
    kke::AnimationSet set(m);
    WarpTrack t = kke::bakeWarpTrack(set, m, 0, 1);
    EXPECT_EQ(t.clip, "Vault_Clip");
    ASSERT_GT(t.path.size(), 20u);
    EXPECT_NEAR(glm::length(t.path.front()), 0.0f, 1e-6f);
    EXPECT_NEAR(t.peak(), 0.7f, 0.01f);
    ASSERT_TRUE(kke::findVaultWindows(t, &set, &m, 0, 4, 5));
    EXPECT_NEAR(t.obstacleHeight, 1.1f, 0.01f); // the left hand (1.15) less a palm
    EXPECT_TRUE(kke::bakeWarpTrack(set, m, 3, 1).path.empty()); // no such clip
}

namespace {

// A climb onto a 1 m top made in place (no root travel; the ledge is fixed
// in the clip's frame: face at z = 0.4, forward +z): the hands hold the
// edge (1.05 m, 0.48 m out) for the first half, the feet leave the floor
// at 0.2 s, are up by 0.6 s in front of the face, then step onto the top.
kke::ModelData inPlaceClimb() {
    kke::ModelData m;
    auto bone = [&](const char* name, int parent, glm::vec3 at) {
        kke::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        m.bones.push_back(b);
    };
    bone("root", -1, glm::vec3(0.0f));
    bone("pelvis", 0, glm::vec3(0, 0.9f, 0));
    bone("thigh_l", 1, glm::vec3(0.1f, 0, 0));
    bone("thigh_r", 1, glm::vec3(-0.1f, 0, 0));
    bone("hand_l", 0, glm::vec3(0.2f, 1.05f, 0.48f));
    bone("hand_r", 0, glm::vec3(-0.2f, 1.05f, 0.48f));
    bone("foot_l", 0, glm::vec3(0.1f, 0.1f, 0.0f)); // ankles 0.1 m up at rest
    bone("foot_r", 0, glm::vec3(-0.1f, 0.1f, 0.0f));
    kke::ModelAnimation a;
    a.name = "Climb_In_Place";
    a.sampleRate = 30.0f;
    a.duration = 1.0f;
    auto at = [](glm::vec3 p) { return glm::translate(glm::mat4(1.0f), p); };
    for (int f = 0; f <= 30; ++f) {
        const float t = static_cast<float>(f) / 30.0f;
        const float lift = std::clamp((t - 0.2f) / 0.4f, 0.0f, 1.0f), step = std::clamp((t - 0.6f) / 0.3f, 0.0f, 1.0f);
        const glm::vec3 foot(0.0f, 0.1f + lift, 0.7f * step);
        // The hands hold to 0.5 s, then let go upward (the arms coming up).
        const float off = std::clamp((t - 0.5f) / 0.2f, 0.0f, 1.0f);
        const glm::vec3 hand(0.0f, 1.05f + 0.6f * off, 0.48f);
        a.frames.push_back({ glm::mat4(1.0f), at(glm::vec3(0, 0.9f + lift, 0.6f * step)), m.bones[2].localRest, m.bones[3].localRest,
                             at(hand + glm::vec3(0.2f, 0, 0)), at(hand + glm::vec3(-0.2f, 0, 0)), at(foot + glm::vec3(0.1f, 0, 0)),
                             at(foot + glm::vec3(-0.1f, 0, 0)) });
    }
    m.animations.push_back(a);
    return m;
}

} // namespace

// The contact path: up is the floor under the feet (0 to the top's 1 m,
// never back down), the hands hold where they took the edge, and the holds
// go into the track (and its JSON) for the runtime's contact IK.
TEST(MotionWarp, ContactPathFollowsTheFeetsFloorAndTheHolds) {
    const kke::ModelData m = inPlaceClimb();
    kke::AnimationSet set(m);
    WarpTrack t = kke::bakeWarpTrack(set, m, 0, 1);
    const int limbs[4] = { 4, 5, 6, 7 };
    ASSERT_TRUE(kke::bakeContactPath(t, set, m, 0, 1, limbs, 0.1f, 1.1f, 1.05f));
    ASSERT_GT(t.path.size(), 25u);
    EXPECT_NEAR(t.path.front().y, 0.0f, 1e-4f);
    EXPECT_NEAR(t.path.back().y, 1.0f, 0.02f);
    for (size_t i = 1; i < t.path.size(); ++i) EXPECT_GE(t.path[i].y, t.path[i - 1].y - 1e-5f);
    // Before the feet leave the floor the body has not risen.
    EXPECT_NEAR(t.at(0.15f).y, 0.0f, 0.02f);
    const kke::WarpContact* hl = t.contactAt(kke::WarpHandL, 0.3f);
    const kke::WarpContact* hr = t.contactAt(kke::WarpHandR, 0.3f);
    ASSERT_NE(hl, nullptr);
    ASSERT_NE(hr, nullptr);
    EXPECT_NEAR(hl->start, 0.0f, 0.05f);
    EXPECT_NEAR(hl->end, 0.5f, 0.07f);
    EXPECT_EQ(t.contactAt(kke::WarpHandL, 0.9f), nullptr); // let go
    // The hand holds still: with no travel in the clip the body does not
    // slide across while it holds.
    EXPECT_NEAR(t.at(0.4f).z, t.at(0.0f).z, 0.02f);
    EXPECT_NEAR(t.at(0.4f).x, t.at(0.0f).x, 0.02f);
    EXPECT_NE(t.contactAt(kke::WarpFootL, 0.05f), nullptr); // on the floor at the start

    WarpTrack back;
    std::string err;
    ASSERT_TRUE(back.fromJson(t.toJson(), &err)) << err;
    ASSERT_EQ(back.contacts.size(), t.contacts.size());
    for (size_t i = 0; i < t.contacts.size(); ++i) {
        EXPECT_EQ(back.contacts[i].limb, t.contacts[i].limb);
        EXPECT_NEAR(back.contacts[i].start, t.contacts[i].start, 1e-5f);
        EXPECT_NEAR(back.contacts[i].end, t.contacts[i].end, 1e-5f);
        EXPECT_NEAR(glm::length(back.contacts[i].offset - t.contacts[i].offset), 0.0f, 1e-5f);
    }
}

// A hand moving forward at edge height is reaching, not holding; a clip
// whose limbs never hold anything gives no contact path.
TEST(MotionWarp, AReachIsNotAHoldAndNoHoldsMeansNoPath) {
    kke::ModelData m = inPlaceClimb();
    for (size_t f = 0; f < m.animations[0].frames.size(); ++f) {
        const float t = static_cast<float>(f) / 30.0f;
        for (int h = 4; h <= 5; ++h) // the hands sweep forward 2 m/s at edge height
            m.animations[0].frames[f][static_cast<size_t>(h)] = glm::translate(glm::mat4(1.0f), glm::vec3(h == 4 ? 0.2f : -0.2f, 1.05f, 2.0f * t));
    }
    kke::AnimationSet set(m);
    WarpTrack t = kke::bakeWarpTrack(set, m, 0, 1);
    const int limbs[4] = { 4, 5, 6, 7 };
    ASSERT_TRUE(kke::bakeContactPath(t, set, m, 0, 1, limbs, 0.1f, 1.1f, 1.05f)); // the feet still hold
    EXPECT_EQ(t.contactAt(kke::WarpHandL, 0.3f), nullptr);
    EXPECT_EQ(t.contactAt(kke::WarpHandR, 0.3f), nullptr);
    const int none[4] = { 4, 5, -1, -1 };
    WarpTrack u = kke::bakeWarpTrack(set, m, 0, 1);
    const size_t before = u.path.size();
    EXPECT_FALSE(kke::bakeContactPath(u, set, m, 0, 1, none, 0.1f, 1.1f, 1.05f));
    EXPECT_EQ(u.path.size(), before);
}

// AnimationSet::moveBone hands the callback each sample's clip time.
TEST(MotionWarp, MoveBoneGivesTheClipTime) {
    const kke::ModelData m = inPlaceClimb();
    kke::AnimationSet set(m);
    float lo = 1e9f, hi = -1e9f;
    set.moveBone(m, 1, 0, [&](const glm::vec3& at, const glm::vec3&, float time) {
        lo = std::min(lo, time);
        hi = std::max(hi, time);
        return at - glm::vec3(0.0f, time, 0.0f);
    });
    EXPECT_NEAR(lo, 0.0f, 1e-5f);
    EXPECT_NEAR(hi, 1.0f, 1e-4f);
    const std::vector<glm::vec3> p = set.boneTrack(m, 1, 0, 3);
    EXPECT_NEAR(p.back().y, 0.9f + 1.0f - 1.0f, 0.02f); // lifted 1 m by the clip, 1 m taken out at t = 1
}
