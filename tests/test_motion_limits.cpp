// Human speed and acceleration limits on what the layers add to a clip,
// the twitch and stance-slide meters, the stride speed of a walk clip,
// the retargeted character's pinned hands and feet, the standing foot held
// by its ball until the other takes the weight, and hands kept out of
// boxes (task 122b, khy/MotionLimits.h, khy/CharacterIk.h).

#include "khy/MotionLimits.h"

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/CharacterIk.h"
#include "khy/ModelAsset.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <filesystem>

namespace {

// A tiny arm: root -> upperarm_l -> lowerarm_l -> hand_l, along +X.
khy::ModelData tinyArm() {
    khy::ModelData m;
    auto add = [&m](const char* name, int parent, const glm::vec3& at) {
        khy::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        m.bones.push_back(b);
    };
    add("root", -1, glm::vec3(0.0f));
    add("upperarm_l", 0, glm::vec3(0.2f, 1.4f, 0.0f));
    add("lowerarm_l", 1, glm::vec3(0.3f, 0.0f, 0.0f));
    add("hand_l", 2, glm::vec3(0.28f, 0.0f, 0.0f));
    return m;
}

khy::Pose restOf(const khy::ModelData& m) {
    khy::Pose p(m.bones.size());
    for (size_t i = 0; i < m.bones.size(); ++i) p[i].t = glm::vec3(m.bones[i].localRest[3]);
    return p;
}

float angleDeg(const glm::quat& a, const glm::quat& b) {
    return glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(glm::normalize(a), glm::normalize(b))))));
}

struct Mannequin {
    khy::ModelData rig;
    std::unique_ptr<khy::AnimationSet> set;
    glm::mat4 facing{1.0f}; // turns the model to face -Z
    bool ok = false;
};
Mannequin& mannequin() {
    static Mannequin m = [] {
        Mannequin x;
        const std::filesystem::path f = std::filesystem::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
        if (!std::filesystem::exists(f)) return x;
        x.rig = khy::loadModel(f.string());
        x.set = std::make_unique<khy::AnimationSet>(x.rig);
        const glm::vec3 fwd = khy::modelForward(x.rig);
        const float yaw = 180.0f - glm::degrees(std::atan2(fwd.x, fwd.z));
        x.facing = glm::rotate(glm::mat4(1.0f), glm::radians(yaw), glm::vec3(0, 1, 0));
        x.ok = !x.rig.bones.empty() && x.set->find("Walk_Loop") >= 0;
        return x;
    }();
    return m;
}

} // namespace

TEST(MotionLimits, AJumpTheLayersMakeIsSpreadOverFramesAtHumanSpeed) {
    const khy::ModelData rig = tinyArm();
    khy::PoseRateLimiter lim(rig);
    const khy::Pose clip = restOf(rig);
    const float dt = 1.0f / 60.0f;
    khy::Pose start = clip;
    lim.apply(clip, start, dt); // the first frame: taken as it is
    khy::Pose want = clip;
    want[2].r = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 0, 1)); // the forearm snaps 90 degrees
    const float vmax = glm::degrees(lim.settings().arm.speed), amax = glm::degrees(lim.settings().arm.accel);
    glm::quat last = clip[2].r;
    float lastSpeed = 0.0f, worstSpeed = 0.0f, worstAccel = 0.0f, angle = 0.0f;
    int frames = 0;
    for (; frames < 240; ++frames) {
        khy::Pose p = want;
        lim.apply(clip, p, dt);
        const float step = angleDeg(last, p[2].r);
        const float speed = step / dt;
        worstSpeed = std::max(worstSpeed, speed);
        worstAccel = std::max(worstAccel, std::abs(speed - lastSpeed) / dt);
        lastSpeed = speed;
        last = p[2].r;
        angle = angleDeg(clip[2].r, p[2].r);
        if (angle > 89.99f) break;
    }
    EXPECT_GT(frames, 10) << "not in one frame";
    EXPECT_LT(frames, 60) << "but within a second";
    EXPECT_LE(worstSpeed, vmax * 1.01f);
    EXPECT_LE(worstAccel, amax * 1.2f); // (the last frame lands on the goal: up to a frame's rounding more)
    EXPECT_NEAR(angle, 90.0f, 0.05f) << "gets there, no overshoot";
    // And stays (no swing back past it).
    for (int i = 0; i < 30; ++i) {
        khy::Pose p = want;
        lim.apply(clip, p, dt);
        EXPECT_NEAR(angleDeg(clip[2].r, p[2].r), 90.0f, 0.05f);
    }
}

TEST(MotionLimits, TheClipsOwnMotionGoesThrough) {
    const khy::ModelData rig = tinyArm();
    khy::PoseRateLimiter lim(rig);
    const float dt = 1.0f / 60.0f;
    // The clip swings the arm 1500 degrees/s, faster than the limit; the layers add nothing.
    for (int i = 0; i < 30; ++i) {
        khy::Pose clip = restOf(rig);
        clip[1].r = glm::angleAxis(glm::radians(25.0f * static_cast<float>(i)), glm::vec3(0, 1, 0));
        khy::Pose p = clip;
        lim.apply(clip, p, dt);
        EXPECT_LT(angleDeg(p[1].r, clip[1].r), 0.01f);
    }
}

TEST(MotionLimits, ASuperpowerIsUnlimitedAndTheLimitsEaseBackIn) {
    const khy::ModelData rig = tinyArm();
    khy::PoseRateLimiter lim(rig);
    const khy::Pose clip = restOf(rig);
    const float dt = 1.0f / 60.0f;
    khy::Pose first = clip;
    lim.apply(clip, first, dt);
    lim.unlimited(0.5f);
    // Eased off over relaxSeconds, then a snap goes through in a frame.
    for (int i = 0; i < 20; ++i) {
        khy::Pose p = clip;
        lim.apply(clip, p, dt);
    }
    khy::Pose want = clip;
    want[2].r = glm::angleAxis(glm::radians(80.0f), glm::vec3(0, 0, 1));
    khy::Pose p = want;
    lim.apply(clip, p, dt);
    EXPECT_LT(angleDeg(p[2].r, want[2].r), 0.5f);
    // Off: the same with the limits off altogether.
    khy::PoseRateLimiter off(rig);
    off.settings().on = false;
    khy::Pose q = want;
    off.apply(clip, q, dt);
    off.apply(clip, q, dt);
    EXPECT_LT(angleDeg(q[2].r, want[2].r), 0.01f);
}

TEST(MotionLimits, TheTwitchMeterFindsAFiveCentimetreJump) {
    const khy::ModelData rig = tinyArm();
    khy::TwitchMeter m(rig, { "hand_l" });
    ASSERT_TRUE(m.valid());
    const khy::Pose clip = restOf(rig);
    const float dt = 1.0f / 60.0f;
    // Smooth: the hand eases 10 cm over a second.
    for (int i = 0; i < 60; ++i) {
        khy::Pose p = clip;
        const float t = static_cast<float>(i) / 59.0f;
        p[3].t.y += 0.1f * t * t * (3.0f - 2.0f * t);
        m.feed(rig, clip, p, dt);
    }
    EXPECT_EQ(m.framesOver(), 0u);
    EXPECT_LT(m.worstSpeed(), 0.2f);
    // A jump of 5 cm in one frame and back.
    khy::Pose p = clip;
    p[3].t.y += 0.1f + 0.05f;
    m.feed(rig, clip, p, dt);
    p[3].t.y -= 0.05f;
    m.feed(rig, clip, p, dt);
    EXPECT_GE(m.framesOver(), 1u);
    EXPECT_NEAR(m.worstSpeed(), 3.0f, 0.05f);
    const std::vector<khy::TwitchMeter::Joint> r = m.report();
    ASSERT_EQ(r.size(), 1u);
    EXPECT_EQ(r[0].name, "hand_l");
}

// A foot (here the hand bone) held still while the clip's moves sharply
// (a foot the lock keeps on the ground while the clip strikes it down) is
// not a twitch: the drawn joint moves less sharply than the clip, not more.
TEST(MotionLimits, HoldingAJointStillWhileTheClipMovesItIsNoTwitch) {
    const khy::ModelData rig = tinyArm();
    khy::TwitchMeter m(rig, { "hand_l" });
    const float dt = 1.0f / 60.0f;
    const khy::Pose held = restOf(rig);
    for (int i = 0; i < 120; ++i) {
        khy::Pose clip = held;
        clip[3].t.y += (i / 6) % 2 ? 0.08f : 0.0f; // the clip's hand jumps 8 cm every 6 frames
        m.feed(rig, clip, held, dt);
    }
    EXPECT_EQ(m.framesOver(), 0u);
    EXPECT_LT(m.worstAccel(), 1e-3f);
}

// The smoothed reference (Limits::smoothed): a joint is judged against its own path smoothed over a few frames,
// the clip is not needed. A smooth move is no twitch, a 3 cm pop in one frame is; with minusClip the clip's own
// kinks (a foot strike) are taken off, so a pop that is in the clip too does not count.
TEST(MotionLimits, TheSmoothedReferenceFindsAPopAndLetsASmoothMoveBe) {
    const khy::ModelData rig = tinyArm();
    const khy::Pose clip = restOf(rig);
    const float dt = 1.0f / 60.0f;
    auto run = [&](bool minusClip, bool popInClip) {
        khy::TwitchMeter m(rig, { "hand_l" });
        m.limits().smoothed = true;
        m.limits().minusClip = minusClip;
        for (int i = 0; i < 90; ++i) {
            khy::Pose c = clip, p = clip;
            const float t = static_cast<float>(i) / 89.0f;
            const float ease = 0.3f * t * t * (3.0f - 2.0f * t); // 30 cm over 1.5 s: smooth
            p[3].t.y += ease;
            c[3].t.y += ease;
            if (i == 45) {
                p[3].t.y += 0.03f; // a pop for one frame
                if (popInClip) c[3].t.y += 0.03f;
            }
            m.feed(rig, c, p, dt);
        }
        return m.framesOver();
    };
    khy::TwitchMeter smooth(rig, { "hand_l" });
    smooth.limits().smoothed = true;
    for (int i = 0; i < 90; ++i) {
        khy::Pose p = clip;
        const float t = static_cast<float>(i) / 89.0f;
        p[3].t.y += 0.3f * t * t * (3.0f - 2.0f * t);
        smooth.feed(rig, clip, p, dt);
    }
    EXPECT_EQ(smooth.framesOver(), 0u) << "a smooth move is no twitch";
    EXPECT_GE(run(true, false), 1u) << "a 3 cm pop only in the drawn joint";
    EXPECT_GE(run(false, true), 1u) << "without minusClip a pop in the clip counts too";
    EXPECT_EQ(run(true, true), 0u) << "the clip pops the same: not the layers' doing";
}

TEST(MotionLimits, StanceSlideCountsOnlyTheStandingFootInSingleSupport) {
    khy::StanceSlideMeter m;
    const float dt = 1.0f / 60.0f;
    glm::vec3 feet[2] = { glm::vec3(0.0f), glm::vec3(0.3f, 0.0f, 0.0f) };
    for (int step = 0; step < 4; ++step) {
        const int stand = step % 2;
        for (int i = 0; i < 30; ++i) {
            const bool down[2] = { stand == 0, stand == 1 };
            feet[stand].z += 0.001f; // 1 mm a frame: 3 cm over the step
            feet[1 - stand].z -= 0.03f; // the swinging foot goes on: not counted
            m.feed(feet, down, dt);
        }
    }
    const bool both[2] = { true, true };
    m.feed(feet, both, dt);
    const khy::StanceSlideMeter::Result r = m.result();
    EXPECT_EQ(r.phases, 4);
    EXPECT_NEAR(r.meanCm, 2.9, 0.15);
    EXPECT_NEAR(r.meanSpeedCmS, 6.0, 0.5);
}

TEST(MotionLimits, TheWalkClipsStrideSpeedIsMeasured) {
    Mannequin& m = mannequin();
    if (!m.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    const float walk = khy::clipStrideSpeed(m.rig, *m.set, m.set->find("Walk_Loop"));
    const float jog = khy::clipStrideSpeed(m.rig, *m.set, m.set->find("Jog_Fwd_Loop"));
    const float idle = khy::clipStrideSpeed(m.rig, *m.set, m.set->find("Idle_Loop"));
    std::printf("stride speed: walk %.2f m/s, jog %.2f m/s, idle %.2f m/s\n", double(walk), double(jog), double(idle));
    if (std::getenv("KHY_DBG_STRIDE")) {
        int ball = -1, pelvis = -1;
        for (size_t b = 0; b < m.rig.bones.size(); ++b) {
            const std::string c = khy::canonicalBoneName(m.rig.bones[b].name);
            if (c == "ball_l") ball = static_cast<int>(b);
            if (c == "pelvis") pelvis = static_cast<int>(b);
        }
        const glm::vec3 fwd = khy::modelForward(m.rig);
        std::printf("fwd %.2f %.2f %.2f\n", double(fwd.x), double(fwd.y), double(fwd.z));
        for (const char* n : { "Walk_Loop", "Jog_Fwd_Loop" }) {
            const int c = m.set->find(n);
            const float len = m.set->duration(c);
            khy::Pose p;
            for (int k = 0; k <= 24; ++k) {
                m.set->sample(c, len * float(k) / 24.0f, true, p);
                const std::vector<glm::mat4> w = khy::poseToModel(m.rig, p);
                std::printf("%s %.3f ball %.3f %.3f %.3f pelvis %.3f %.3f %.3f\n", n, double(len * float(k) / 24.0f), double(w[size_t(ball)][3].x), double(w[size_t(ball)][3].y),
                            double(w[size_t(ball)][3].z), double(w[size_t(pelvis)][3].x), double(w[size_t(pelvis)][3].y), double(w[size_t(pelvis)][3].z));
            }
        }
    }
    EXPECT_GT(walk, 0.7f);
    EXPECT_LT(walk, 2.2f);
    EXPECT_GT(jog, walk + 0.5f);
    EXPECT_EQ(idle, 0.0f) << "an idle does not walk";
}

namespace {
// Walks the mannequin's walk clip in place for `seconds` while the body
// goes on at `speed` (m/s, toward -Z), CharacterIk on a flat floor; the
// standing foot's slide over the ground per single-support phase.
khy::StanceSlideMeter::Result walkAndMeasure(float speed, bool weightTransfer, float seconds = 6.0f) {
    Mannequin& m = mannequin();
    khy::CharacterIk::Settings s;
    s.footLock.ballPivot = s.footLock.weightTransfer = weightTransfer;
    khy::CharacterIk ik(m.rig, &m.rig, s);
    khy::Animator a(*m.set);
    a.play(a.addClipState("walk", m.set->find("Walk_Loop")), 0.0f);
    const int ballL = [&] {
        for (size_t b = 0; b < m.rig.bones.size(); ++b)
            if (khy::canonicalBoneName(m.rig.bones[b].name) == "ball_l") return static_cast<int>(b);
        return -1;
    }();
    const int ballR = [&] {
        for (size_t b = 0; b < m.rig.bones.size(); ++b)
            if (khy::canonicalBoneName(m.rig.bones[b].name) == "ball_r") return static_cast<int>(b);
        return -1;
    }();
    khy::StanceSlideMeter meter;
    if (ballL < 0 || ballR < 0) return meter.result();
    auto ground = [](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        hit = glm::vec3(from.x, 0.0f, from.z);
        normal = glm::vec3(0, 1, 0);
        return true;
    };
    const float dt = 1.0f / 60.0f;
    const int frames = static_cast<int>(seconds / dt);
    for (int i = 0; i < frames; ++i) {
        a.update(dt);
        khy::Pose pose = a.pose();
        const glm::mat4 toWorld = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -speed * dt * static_cast<float>(i))) * m.facing;
        ik.apply(m.rig, pose, toWorld, ground, glm::vec3(0.0f, 0.0f, -speed), dt);
        if (i < 60) continue; // the first second settles the locks
        const std::vector<glm::mat4> w = khy::poseToModel(m.rig, pose);
        const glm::vec3 feet[2] = { glm::vec3(toWorld * w[static_cast<size_t>(ballL)][3]), glm::vec3(toWorld * w[static_cast<size_t>(ballR)][3]) };
        const bool down[2] = { ik.clipPlanted(khy::CharacterIk::Left), ik.clipPlanted(khy::CharacterIk::Right) };
        meter.feed(feet, down, dt);
    }
    return meter.result();
}
} // namespace

TEST(MotionLimits, TheStandingFootStaysPutUntilTheOtherTakesTheWeight) {
    Mannequin& m = mannequin();
    if (!m.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    const float stride = khy::clipStrideSpeed(m.rig, *m.set, m.set->find("Walk_Loop"));
    ASSERT_GT(stride, 0.5f);
    const khy::StanceSlideMeter::Result before = walkAndMeasure(1.6f, false);
    const khy::StanceSlideMeter::Result held = walkAndMeasure(1.6f, true);
    const khy::StanceSlideMeter::Result matched = walkAndMeasure(stride, true);
    std::printf("stance slide per single step: lock by the ankle at 1.6 m/s %.2f cm (worst %.2f, %d steps); by the ball with weight "
                "transfer %.2f cm (worst %.2f); at the stride's own %.2f m/s %.2f cm (worst %.2f)\n",
                before.meanCm, before.worstCm, before.phases, held.meanCm, held.worstCm, double(stride), matched.meanCm, matched.worstCm);
    ASSERT_GT(matched.phases, 6);
    EXPECT_LT(held.meanCm, before.meanCm);
    EXPECT_LT(matched.meanCm, 1.0) << "the standing foot under a centimetre a step";
    EXPECT_LT(matched.worstCm, 2.0);
}

TEST(MotionLimits, AHandStaysOutOfABoxWithOnlyTheSqueeze) {
    Mannequin& m = mannequin();
    if (!m.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    khy::Pose pose = m.set->restPose();
    const glm::mat4 toWorld = m.facing;
    const std::vector<glm::mat4> w = khy::poseToModel(m.rig, pose);
    int hand = -1;
    for (size_t b = 0; b < m.rig.bones.size(); ++b)
        if (khy::canonicalBoneName(m.rig.bones[b].name) == "hand_r") hand = static_cast<int>(b);
    ASSERT_GE(hand, 0);
    // A box on a table in front of the right hip; the hand is sent into its middle.
    (void)w;
    const glm::vec3 at(0.22f, 0.95f, -0.38f);
    const glm::mat4 box = glm::translate(glm::mat4(1.0f), at + glm::vec3(0.0f, -0.05f, 0.0f));
    const glm::vec3 half(0.07f, 0.07f, 0.07f);
    auto ground = [](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        hit = glm::vec3(from.x, 0.0f, from.z);
        normal = glm::vec3(0, 1, 0);
        return true;
    };
    float depthWithout = 0.0f, depthWith = 0.0f;
    for (int pass = 0; pass < 2; ++pass) {
        khy::CharacterIk k(m.rig, &m.rig);
        khy::Pose p;
        for (int i = 0; i < 40; ++i) {
            p = m.set->restPose();
            k.hand(khy::CharacterIk::Right, at + glm::vec3(0.0f, -0.05f, 0.0f));
            if (pass == 1) k.handKeepOut(khy::CharacterIk::Right, box, half, 0.004f);
            k.apply(m.rig, p, toWorld, ground, glm::vec3(0.0f), 1.0f / 60.0f);
        }
        const float d = k.handDepth(m.rig, p, toWorld, khy::CharacterIk::Right, box, half);
        (pass == 0 ? depthWithout : depthWith) = d;
    }
    std::printf("hand in the box: %.1f mm sent into it plainly, %.1f mm kept out\n", double(depthWithout * 1000.0f), double(depthWith * 1000.0f));
    EXPECT_GT(depthWithout, 0.05f);
    EXPECT_LT(depthWith, 0.0045f) << "the squeeze (4 mm), no more";
}

TEST(MotionLimits, ARetargetedCharactersFeetLandWhereTheSourcesAre) {
    Mannequin& m = mannequin();
    if (!m.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    // The same skeleton with longer shins and forearms (a stylised character): the limbs can reach the source's ends.
    khy::ModelData other = m.rig;
    for (khy::ModelBone& b : other.bones) {
        const std::string c = khy::canonicalBoneName(b.name);
        if (c == "foot_l" || c == "foot_r") b.localRest[3] = glm::vec4(glm::vec3(b.localRest[3]) * 1.12f, 1.0f);
        if (c == "hand_l" || c == "hand_r") b.localRest[3] = glm::vec4(glm::vec3(b.localRest[3]) * 1.15f, 1.0f);
    }
    khy::PoseRetarget rt(m.rig, other, khy::matchBones(m.rig, other), true);
    ASSERT_TRUE(rt.valid());
    khy::RetargetPins pins(m.rig, other, rt.placement());
    ASSERT_TRUE(pins.valid());
    khy::Animator a(*m.set);
    a.play(a.addClipState("walk", m.set->find("Walk_Loop")), 0.0f);
    a.update(0.3f);
    std::vector<glm::mat4> src;
    khy::poseToLocals(a.pose(), src);
    std::vector<glm::mat4> plain(other.bones.size()), pinned;
    rt.apply(src, plain);
    pinned = plain;
    pins.apply(m.rig, src, other, pinned);
    auto modelOf = [](const khy::ModelData& md, const std::vector<glm::mat4>& locals) {
        std::vector<glm::mat4> w(locals.size());
        for (size_t b = 0; b < locals.size(); ++b) {
            const int p = md.bones[b].parent;
            w[b] = p >= 0 ? w[static_cast<size_t>(p)] * locals[b] : locals[b];
        }
        return w;
    };
    const std::vector<glm::mat4> s = modelOf(m.rig, src), wp = modelOf(other, plain), wq = modelOf(other, pinned);
    const glm::mat4 toTarget = glm::inverse(rt.placement());
    float gapPlain = 0.0f, gapPinned = 0.0f;
    for (const char* n : { "foot_l", "foot_r", "hand_l", "hand_r" }) {
        int bs = -1, bt = -1;
        for (size_t b = 0; b < m.rig.bones.size(); ++b)
            if (khy::canonicalBoneName(m.rig.bones[b].name) == n) bs = static_cast<int>(b);
        for (size_t b = 0; b < other.bones.size(); ++b)
            if (khy::canonicalBoneName(other.bones[b].name) == n) bt = static_cast<int>(b);
        ASSERT_GE(bs, 0);
        ASSERT_GE(bt, 0);
        const glm::vec3 want = glm::vec3(toTarget * glm::vec4(glm::vec3(s[static_cast<size_t>(bs)][3]), 1.0f));
        std::printf("  %s: plain %.1f cm, pinned %.2f cm\n", n, double(glm::distance(want, glm::vec3(wp[static_cast<size_t>(bt)][3])) * 100.0f),
                    double(glm::distance(want, glm::vec3(wq[static_cast<size_t>(bt)][3])) * 100.0f));
        gapPlain = std::max(gapPlain, glm::distance(want, glm::vec3(wp[static_cast<size_t>(bt)][3])));
        gapPinned = std::max(gapPinned, glm::distance(want, glm::vec3(wq[static_cast<size_t>(bt)][3])));
    }
    std::printf("retargeted ends off the source's: %.1f cm plain, %.2f cm pinned\n", double(gapPlain * 100.0f), double(gapPinned * 100.0f));
    EXPECT_GT(gapPlain, 0.02f);
    EXPECT_LT(gapPinned, 0.005f);
}
