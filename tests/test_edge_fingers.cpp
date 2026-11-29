#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/EdgeFingers.h"
#include "khy/Equipment.h"

#include <gtest/gtest.h>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>

// Task 121c: fingers on a held edge (khy/EdgeFingers.h), on the UAL
// mannequin (CC0, shipped in assets/animations) in its rest pose (a
// T-pose: fingers straight out, palms down). The block's corner is put
// under the hand with its face toward the wrist, as a ledge a hanging
// hand holds: the fingers over the top, pointing in.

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

glm::vec3 pos(const std::vector<glm::mat4>& w, int b) { return glm::vec3(w[static_cast<size_t>(b)][3]); }

glm::quat rot(const std::vector<glm::mat4>& w, int b) {
    glm::mat3 r(w[static_cast<size_t>(b)]);
    for (int i = 0; i < 3; ++i) r[i] = glm::normalize(r[i]);
    return glm::normalize(glm::quat_cast(r));
}

// The hand's directions in the rest pose (model space).
struct HandFrame {
    glm::vec3 fingers, palm, knuckles;
};
HandFrame frameOf(const khy::HandRig& h, const std::vector<glm::mat4>& w) {
    const glm::quat r = rot(w, h.hand);
    HandFrame f;
    f.fingers = glm::normalize(r * h.fingers);
    f.palm = glm::normalize(r * h.palmNormal);
    f.knuckles = (pos(w, h.finger[0][0]) + pos(w, h.finger[1][0]) + pos(w, h.finger[2][0]) + pos(w, h.finger[3][0])) * 0.25f;
    return f;
}

// A corner under the fingers: the top `below` m under the knuckles' pads
// (along the palm), the face `back` m toward the wrist from the knuckles.
khy::EdgeSolid cornerUnder(const khy::HandRig& h, const HandFrame& f, float below, float back) {
    khy::EdgeSolid e;
    e.up = -f.palm;
    e.out = -f.fingers;
    e.out = glm::normalize(e.out - e.up * glm::dot(e.out, e.up));
    e.corner = f.knuckles + f.palm * (h.fingerRadius + below) - f.fingers * back;
    return e;
}

// Every frame for `seconds` at 60 fps with the hand holding.
std::vector<glm::mat4> holdFor(khy::EdgeFingers& ef, Pose& p, const khy::HandRig& h, int side, const khy::EdgeSolid& e, float seconds, float hold = 1.0f) {
    std::vector<glm::mat4> w;
    const Pose start = p;
    for (int i = 0; i < static_cast<int>(seconds * 60.0f); ++i) {
        p = start; // the clip's pose each frame
        w = khy::poseToModel(ual(), p);
        ef.apply(ual(), p, h, side, e, hold, 1.0f / 60.0f, w);
    }
    return w;
}

} // namespace

TEST(EdgeFingers, CornerDistanceIsSignedAndRoundOverTheLip) {
    khy::EdgeSolid e; // top y = 0, face z = 0, the block at y < 0, z < 0
    EXPECT_NEAR(e.distance({ 0.0f, 0.02f, -0.1f }), 0.02f, 1e-6f);   // above the top
    EXPECT_NEAR(e.distance({ 0.0f, -0.1f, 0.03f }), 0.03f, 1e-6f);   // in front of the face
    EXPECT_NEAR(e.distance({ 0.0f, 0.03f, 0.04f }), 0.05f, 1e-6f);   // round the corner
    EXPECT_NEAR(e.distance({ 0.0f, -0.01f, -0.2f }), -0.01f, 1e-6f); // just under the top
    EXPECT_NEAR(e.distance({ 0.0f, -0.3f, -0.02f }), -0.02f, 1e-6f); // just behind the face
}

TEST(EdgeFingers, FingersAboveTheTopCurlDownOntoIt) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    for (int s = 0; s < 2; ++s) {
        const khy::HandRig h = khy::makeHandRig(ual(), s == 0);
        ASSERT_TRUE(h.valid());
        Pose p = set.restPose();
        const HandFrame f = frameOf(h, khy::poseToModel(ual(), p));
        // The top 1.5 cm under the pads, the lip 1 cm behind the knuckles.
        const khy::EdgeSolid e = cornerUnder(h, f, 0.015f, 0.01f);
        const khy::EdgeFingers::Contact before = khy::EdgeFingers::measure(h, e, khy::poseToModel(ual(), p));
        khy::EdgeFingers ef;
        const std::vector<glm::mat4> w = holdFor(ef, p, h, s, e, 1.0f);
        const khy::EdgeFingers::Contact& c = ef.contact(s);
        EXPECT_TRUE(c.placed);
        for (int k = 0; k < 4; ++k) {
            EXPECT_GT(before.gap[static_cast<size_t>(k)], 0.01f) << "finger " << k;
            // On it: pads within a millimetre of the skin pressed in by the squeeze, nothing deeper.
            EXPECT_LT(c.gap[static_cast<size_t>(k)], 0.001f) << (s == 0 ? "left" : "right") << " finger " << k;
            EXPECT_LT(c.inside[static_cast<size_t>(k)], 0.003f) << (s == 0 ? "left" : "right") << " finger " << k;
        }
        (void)w;
    }
}

TEST(EdgeFingers, FingersInTheBlockOpenOutOfIt) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    const khy::HandRig h = khy::makeHandRig(ual(), false);
    Pose p = set.restPose();
    std::vector<glm::mat4> w0 = khy::poseToModel(ual(), p);
    const HandFrame f = frameOf(h, w0);
    // Curl the fingers first (as a clip might), then put the top through them.
    khy::GripSurface none;
    khy::wrapFingers(ual(), p, h, none, 0.5f, 0.0f);
    w0 = khy::poseToModel(ual(), p);
    const khy::EdgeSolid e = cornerUnder(h, f, 0.0f, 0.01f);
    const khy::EdgeFingers::Contact before = khy::EdgeFingers::measure(h, e, w0);
    float worstBefore = 0.0f;
    for (int k = 0; k < 4; ++k) worstBefore = std::max(worstBefore, before.inside[static_cast<size_t>(k)]);
    ASSERT_GT(worstBefore, 0.01f); // the curled fingers go well into it
    khy::EdgeFingers ef;
    holdFor(ef, p, h, 1, e, 1.0f);
    for (int k = 0; k < 4; ++k) EXPECT_LT(ef.contact(1).inside[static_cast<size_t>(k)], 0.003f) << "finger " << k;
}

TEST(EdgeFingers, FingersFarFromTheBlockKeepTheClipsBend) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    const khy::HandRig h = khy::makeHandRig(ual(), true);
    Pose p = set.restPose();
    const Pose clip = p;
    const HandFrame f = frameOf(h, khy::poseToModel(ual(), p));
    const khy::EdgeSolid e = cornerUnder(h, f, 0.25f, 0.01f); // 25 cm under: no finger reaches it
    khy::EdgeFingers ef;
    holdFor(ef, p, h, 0, e, 0.5f);
    for (int k = 0; k < 4; ++k)
        for (int j = 0; j < 3; ++j) {
            const size_t b = static_cast<size_t>(h.finger[k][j]);
            EXPECT_GT(std::abs(glm::dot(p[b].r, clip[b].r)), 0.99999f) << "finger " << k << " joint " << j;
        }
}

TEST(EdgeFingers, CatchingAndLettingGoStayUnderTheJointSpeedLimit) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    const khy::HandRig h = khy::makeHandRig(ual(), false);
    const Pose& clip = set.restPose();
    const HandFrame f = frameOf(h, khy::poseToModel(ual(), clip));
    const khy::EdgeSolid e = cornerUnder(h, f, 0.02f, 0.01f);
    khy::EdgeFingers ef;
    const float dt = 1.0f / 60.0f;
    const float limitDeg = glm::degrees(ef.settings().maxSpeed * dt) * 1.05f + 0.05f;
    Pose last = clip;
    float worst = 0.0f;
    // Catch at once (hold 0 -> 1), hold, let go at once, then catch again for a frame at a time.
    for (int i = 0; i < 120; ++i) {
        const float hold = i < 50 ? 1.0f : (i < 90 ? 0.0f : (i % 2 ? 1.0f : 0.0f));
        Pose p = clip;
        std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
        ef.apply(ual(), p, h, 1, e, hold, dt, w);
        for (int k = 0; k < 4; ++k)
            for (int j = 0; j < 3; ++j) {
                const size_t b = static_cast<size_t>(h.finger[k][j]);
                const float d = glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(p[b].r, last[b].r)))));
                worst = std::max(worst, d);
            }
        last = p;
    }
    // Each joint turns at most maxSpeed a frame (plus what the joints before it turned it in
    // its parent: none here, local rotations): far under the 20 degrees a pose pop is.
    EXPECT_LT(worst, limitDeg);
    EXPECT_LT(worst, 20.0f);
    EXPECT_GT(worst, 1.0f); // and it did move
}

TEST(EdgeFingers, ALetGoHandGetsTheClipsFingersBack) {
    NEED_UAL();
    const khy::AnimationSet set(ual());
    const khy::HandRig h = khy::makeHandRig(ual(), true);
    Pose p = set.restPose();
    const Pose clip = p;
    const HandFrame f = frameOf(h, khy::poseToModel(ual(), p));
    const khy::EdgeSolid e = cornerUnder(h, f, 0.015f, 0.01f);
    khy::EdgeFingers ef;
    holdFor(ef, p, h, 0, e, 1.0f, 1.0f);
    p = clip;
    holdFor(ef, p, h, 0, e, 1.0f, 0.0f);
    EXPECT_FALSE(ef.contact(0).placed);
    for (int k = 0; k < 4; ++k)
        for (int j = 0; j < 3; ++j) {
            const size_t b = static_cast<size_t>(h.finger[k][j]);
            EXPECT_GT(std::abs(glm::dot(p[b].r, clip[b].r)), 0.9999f) << "finger " << k << " joint " << j;
        }
}
