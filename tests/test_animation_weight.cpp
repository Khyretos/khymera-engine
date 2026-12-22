#include "khy/AnimPlayer.h"
#include "TimingBudget.h"
#include "khy/AnimRig.h"
#include "khy/CharacterIk.h"
#include "khy/MotionLimits.h"
#include "khy/Inertialization.h"
#include "khy/Locomotion.h"
#include "khy/PosePops.h"
#include "../engine/src/animation/procedural/Balance.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cstdlib>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>

// Task 121, animation weight: inertialized switches, the pose pop
// detector, foot locking, the head-chest-hips turn order and the landing
// dip, on the UAL mannequin (CC0, assets/animations/UAL1_Standard.fbx).
// The walk at the end is the measurement: the starter player's speed
// mixer on a scripted walk, stop, turn on the spot and run with a
// reversal, foot slide per plant and pops counted with the weight layers
// off (the old look) and on.

namespace {

using khy::Pose;

const khy::ModelData& ual() {
    static const khy::ModelData m = [] {
        namespace fs = std::filesystem;
        const fs::path p = fs::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
        return fs::exists(p) ? khy::loadModel(p.string()) : khy::ModelData{};
    }();
    return m;
}

#define NEED_UAL()                                                            \
    if (ual().bones.empty() || ual().meshes.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing"

int bone(const char* name) {
    for (size_t b = 0; b < ual().bones.size(); ++b)
        if (khy::canonicalBoneName(ual().bones[b].name) == name) return static_cast<int>(b);
    return -1;
}

float angleDegrees(const glm::quat& a, const glm::quat& b) {
    return glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(glm::normalize(a), glm::normalize(b))))));
}

float largestTurn(const Pose& a, const Pose& b) {
    float most = 0.0f;
    for (size_t i = 0; i < a.size() && i < b.size(); ++i) most = std::max(most, angleDegrees(a[i].r, b[i].r));
    return most;
}

bool floor0(const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
    hit = glm::vec3(from.x, 0.0f, from.z);
    normal = glm::vec3(0, 1, 0);
    return true;
}

// A bone turning at `rate` rad/s about Z, from angle `start`.
Pose spinning(float start, float rate, float t) {
    Pose p(1);
    p[0].r = glm::angleAxis(start + rate * t, glm::vec3(0, 0, 1));
    p[0].t = glm::vec3(rate * t * 0.1f, 0.0f, 0.0f);
    return p;
}

float yawOf(const glm::quat& q) { // about +Y, of the model's forward (+Z here)
    const glm::vec3 f = q * glm::vec3(0, 0, 1);
    return glm::degrees(std::atan2(f.x, f.z));
}

} // namespace

// ------------------------------------------------------------- inertialization

TEST(Inertialization, WithoutASwitchThePoseIsUntouched) {
    khy::PoseInertializer in;
    for (int i = 0; i < 30; ++i) {
        Pose p = spinning(0.0f, 2.0f, float(i) / 60.0f);
        const Pose want = p;
        in.apply(p, 1.0f / 60.0f);
        EXPECT_LT(angleDegrees(p[0].r, want[0].r), 1e-3f);
        EXPECT_LT(glm::length(p[0].t - want[0].t), 1e-6f);
    }
    EXPECT_FALSE(in.active());
}

TEST(Inertialization, ASwitchKeepsTheMotionGoingThenSettlesOnTheNewPose) {
    khy::PoseInertializer in;
    in.halfLife = 0.1f;
    const float dt = 1.0f / 60.0f;
    Pose last;
    // The old move: spinning one way at 3 rad/s (172 deg/s).
    for (int i = 0; i < 20; ++i) {
        last = spinning(0.0f, 3.0f, float(i) * dt);
        in.apply(last, dt);
    }
    // Switch to a pose 90 degrees away that spins the other way.
    in.transition();
    Pose next = spinning(glm::radians(90.0f), -1.0f, 0.0f);
    in.apply(next, dt);
    // No jump: the first frame moves on from where the body was by about one frame of its old speed (2.9 degrees).
    EXPECT_LT(angleDegrees(next[0].r, last[0].r), 4.0f);
    EXPECT_TRUE(in.active());
    // ... and it ends on the new pose.
    Pose out;
    for (int i = 1; i <= 90; ++i) {
        out = spinning(glm::radians(90.0f), -1.0f, float(i) * dt);
        const Pose source = out;
        in.apply(out, dt);
        if (i == 90) {
            EXPECT_LT(angleDegrees(out[0].r, source[0].r), 0.5f);
        }
    }
    // The offset halves about every half-life: after 1.5 s (15 half-lives) it is gone.
    EXPECT_LT(in.largestOffsetDegrees(), 0.5f);
}

TEST(Inertialization, AnimPlayerSwitchesWithoutAPopAndEndsOnTheNewClip) {
    NEED_UAL();
    khy::AnimationSet set(ual());
    const float dt = 1.0f / 60.0f;
    auto run = [&](bool inertialize, float& firstJump, float& afterOneSecond) {
        khy::AnimPlayer p(set);
        khy::AnimPlay now;
        now.fade = 0.0f;
        p.play("Jog_Fwd_Loop", now);
        for (int i = 0; i < 20; ++i) p.update(dt);
        const Pose before = p.pose();
        khy::AnimPlay sw;
        sw.fade = 0.0f;
        sw.inertialize = inertialize;
        p.play("Idle_Loop", sw);
        p.update(dt);
        firstJump = largestTurn(before, p.pose());
        for (int i = 0; i < 60; ++i) p.update(dt);
        // Against the idle clip on its own at the same time.
        khy::AnimPlayer plain(set);
        plain.play("Idle_Loop", now);
        for (int i = 0; i < 61; ++i) plain.update(dt);
        afterOneSecond = largestTurn(plain.pose(), p.pose());
    };
    float cutJump = 0.0f, cutEnd = 0.0f, inJump = 0.0f, inEnd = 0.0f;
    run(false, cutJump, cutEnd);
    run(true, inJump, inEnd);
    std::printf("[ weight ] jog -> idle: a cut turns a bone %.1f degrees in one frame, inertialized %.1f; after 1 s %.2f degrees from the idle clip\n",
                double(cutJump), double(inJump), double(inEnd));
    EXPECT_GT(cutJump, 20.0f);       // the cut pops
    EXPECT_LT(inJump, cutJump * 0.4f); // the switch doesn't
    EXPECT_LT(inEnd, 1.0f);           // and it ends on the idle
}

TEST(Inertialization, TransitionsFromJsonAndTheDefaultSwitch) {
    NEED_UAL();
    khy::AnimationSet set(ual());
    khy::AnimPlayer p(set);
    std::string err;
    ASSERT_TRUE(p.loadTransitions(R"({"transitions": [{"name": "stop", "clip": "Idle_Loop", "inertialize": true}]})", &err)) << err;
    ASSERT_NE(p.transition("stop"), nullptr);
    EXPECT_TRUE(p.transition("stop")->play.inertialize.value_or(false));
    p.inertialization.byDefault = true;
    p.play("Jog_Fwd_Loop", 0.3f); // the fade is ignored: inertialized
    p.update(1.0f / 60.0f);
    EXPECT_FLOAT_EQ(p.layer(0).current()->weight(), 1.0f);
}

// ------------------------------------------------------------- pose pops

TEST(PosePops, AFlipIsAPopATurningBodyIsNot) {
    khy::PosePopDetector d;
    const float dt = 1.0f / 60.0f;
    Pose p(2);
    for (int i = 0; i < 60; ++i) {
        p[0].r = glm::angleAxis(float(i) * 0.1f, glm::vec3(0, 1, 0)); // 344 deg/s: a fast but real turn
        d.feed(p, dt);
    }
    EXPECT_EQ(d.popCount(), 0u);
    d.note("flip");
    p[1].r = glm::angleAxis(glm::radians(170.0f), glm::vec3(1, 0, 0)); // the arm flips round
    EXPECT_EQ(d.feed(p, dt), 1);
    ASSERT_EQ(d.pops().size(), 1u);
    EXPECT_EQ(d.pops()[0].bone, 1);
    EXPECT_NEAR(d.pops()[0].degrees, 170.0f, 0.5f);
    EXPECT_EQ(d.pops()[0].context, "flip");
    // A teleport on purpose: not compared.
    d.skipNext();
    p[1].r = glm::quat(1, 0, 0, 0);
    EXPECT_EQ(d.feed(p, dt), 0);
    EXPECT_GT(d.popsPerMinute(), 0.0);
}

// ------------------------------------------------------------- turn order, settle

TEST(AnimationWeight, TheHeadLeadsATurnAndTheHipsFollow) {
    NEED_UAL();
    khy::CharacterIk ik(ual(), &ual());
    khy::AnimationSet set(ual());
    const int head = bone("head"), pelvis = bone("pelvis");
    ASSERT_GE(head, 0);
    ASSERT_GE(pelvis, 0);
    const float dt = 1.0f / 60.0f;
    ik.turnTo(0.0f, dt);
    // A quick quarter turn (600 deg/s, Locomotion's rate), measured halfway.
    float yaw = 0.0f, hips = 0.0f;
    Pose p;
    for (int i = 0; i < 5; ++i) {
        yaw = std::min(90.0f, yaw + 600.0f * dt);
        hips = ik.turnTo(yaw, dt);
        p = set.restPose();
        ik.apply(ual(), p, glm::rotate(glm::mat4(1.0f), glm::radians(hips), glm::vec3(0, 1, 0)), floor0, glm::vec3(0.0f), dt);
    }
    EXPECT_LT(hips, yaw - 5.0f); // the hips trail
    const std::vector<glm::mat4> m = khy::poseToModel(ual(), p);
    const std::vector<glm::mat4> rest = khy::poseToModel(ual(), set.restPose());
    auto bodyYaw = [&](int b) {
        glm::mat3 r(m[static_cast<size_t>(b)]), r0(rest[static_cast<size_t>(b)]);
        return yawOf(glm::quat_cast(r) * glm::inverse(glm::quat_cast(r0))) + hips;
    };
    // The head looks close to where the character faces, ahead of the hips.
    EXPECT_NEAR(bodyYaw(head), yaw, 3.0f);
    EXPECT_GT(bodyYaw(head), bodyYaw(pelvis) + 5.0f);
    // Settled: no twist left.
    // (Standing, the feet step round after the hips: G119. They are part of settling.)
    for (int i = 0; i < 90; ++i) {
        hips = ik.turnTo(90.0f, dt);
        p = set.restPose();
        ik.apply(ual(), p, glm::rotate(glm::mat4(1.0f), glm::radians(hips), glm::vec3(0, 1, 0)), floor0, glm::vec3(0.0f), dt);
    }
    EXPECT_NEAR(hips, 90.0f, 0.2f);
    EXPECT_LT(std::abs(ik.twistDegrees()), 0.2f);
}

// G119 round 5 (destruction_demo 9f0c6592f: W D S A every 6 frames, hand_r 60-120 m/s^2 past the twitch limit with a gun
// held out): the facing turns at 600 deg/s that starts and stops in one frame; the chest's share of the twist eased
// (TurnOrder::twistHalfLife) takes the jerk out of the hands, and the head still ends where the character faces.
static float tapTurnHandJerk(float twistHalfLife, float* headOff) {
    khy::CharacterIk ik(ual(), &ual());
    ik.settings().turn.twistHalfLife = twistHalfLife;
    khy::AnimationSet set(ual());
    const int hand = bone("hand_r"), head = bone("head");
    const float dt = 1.0f / 60.0f;
    const float taps[4] = { 0.0f, -90.0f, 180.0f, 90.0f }; // W D S A
    float yaw = 0.0f, worst = 0.0f;
    glm::vec3 h1(0.0f), h2(0.0f);
    const std::vector<glm::mat4> rest = khy::poseToModel(ual(), set.restPose());
    for (int f = 0; f < 150; ++f) {
        const float want = f < 120 ? taps[(f / 6) % 4] : 90.0f;
        float d = std::fmod(want - yaw + 540.0f, 360.0f) - 180.0f;
        yaw += std::clamp(d, -600.0f * dt, 600.0f * dt);
        const float hips = ik.turnTo(yaw, dt);
        Pose p = set.restPose();
        const glm::mat4 toWorld = glm::rotate(glm::mat4(1.0f), glm::radians(hips), glm::vec3(0, 1, 0));
        ik.apply(ual(), p, toWorld, floor0, glm::vec3(0.0f), dt);
        const std::vector<glm::mat4> m = khy::poseToModel(ual(), p);
        const glm::vec3 h(m[size_t(hand)][3]); // in the hips' frame: what the twist adds (the verifier takes the clip's own motion off)
        if (f >= 2 && f < 120) worst = std::max(worst, glm::length(h - 2.0f * h1 + h2) / (dt * dt));
        h2 = h1;
        h1 = h;
        if (f == 149 && headOff) {
            glm::mat3 r(m[size_t(head)]), r0(rest[size_t(head)]);
            *headOff = std::abs(std::fmod(yawOf(glm::quat_cast(r) * glm::inverse(glm::quat_cast(r0))) + hips - yaw + 540.0f, 360.0f) - 180.0f);
        }
    }
    return worst;
}

TEST(AnimationWeight, TapTurnsDoNotJerkTheHands) {
    NEED_UAL();
    float headOn = 0.0f, headOff = 0.0f;
    const float before = tapTurnHandJerk(0.0f, &headOff), after = tapTurnHandJerk(0.05f, &headOn);
    std::printf("[ tapturn ] hand_r peak acceleration %.0f -> %.0f m/s^2; head off the facing at the end %.1f -> %.1f deg\n", double(before),
                double(after), double(headOff), double(headOn));
    EXPECT_LT(after, 0.7f * before);
    EXPECT_LT(headOn, headOff + 1.0f); // the head where it was without the ease
}

// G405 r4: the stair gait keeps the sole's own heel end off a riser: heelBack is at least as far as the fitted sole reaches
// behind the ankle (KD base_steps f595: the heel in the tread above, the foot turned heel up 33 degrees at the plant).
TEST(AnimationWeight, TheStairGaitsHeelIsTheSolesHeel) {
    NEED_UAL();
    khy::CharacterIk ik(ual(), &ual());
    const khy::CharacterIk::Sole& sole = ik.sole(khy::CharacterIk::Left);
    ASSERT_TRUE(sole.valid);
    khy::AnimationSet set(ual());
    const std::vector<glm::mat4> m = khy::poseToModel(ual(), set.restPose());
    const glm::vec3 ankle(m[size_t(bone("foot_l"))][3]), fwd = khy::modelForward(ual());
    float back = 0.0f;
    for (size_t k = 0; k < sole.points.size(); ++k) {
        glm::vec3 q = ik.solePoint(khy::CharacterIk::Left, static_cast<int>(k), m) - ankle;
        q.y = 0.0f;
        back = std::max(back, -glm::dot(q, fwd));
    }
    std::printf("[ heel ] the sole reaches %.3f m behind the ankle; the stair gait's heelBack %.3f m\n", double(back), double(ik.settings().stairs.heelBack));
    EXPECT_GE(ik.settings().stairs.heelBack, std::min(back, 0.15f) - 0.005f);
    EXPECT_LE(ik.settings().stairs.heelBack, 0.15f);
}

TEST(AnimationWeight, ThePelvisDipsOnLandingAndComesBack) {
    NEED_UAL();
    khy::CharacterIk ik(ual(), &ual());
    khy::AnimationSet set(ual());
    const float dt = 1.0f / 60.0f;
    ik.land(6.0f); // from about 1.8 m
    float deepest = 0.0f;
    for (int i = 0; i < 90; ++i) {
        Pose p = set.restPose();
        ik.apply(ual(), p, glm::mat4(1.0f), floor0, glm::vec3(0.0f), dt);
        deepest = std::min(deepest, ik.settleDip());
    }
    EXPECT_LT(deepest, -0.06f);
    EXPECT_GE(deepest, -ik.settings().settle.maxDip - 1e-4f);
    EXPECT_LT(std::abs(ik.settleDip()), 0.01f);
    ik.settings().settle.on = false;
    ik.land(6.0f);
    Pose p = set.restPose();
    ik.apply(ual(), p, glm::mat4(1.0f), floor0, glm::vec3(0.0f), dt);
    EXPECT_FLOAT_EQ(ik.settleDip(), 0.0f);
}

// ------------------------------------------------------------- the walk

namespace {

struct WalkResult {
    khy::CharacterIk::SlideStats slide;
    uint64_t pops = 0, added = 0;
    double popsPerMinute = 0.0;
    int steps = 0;      // small steps taken standing (turning on the spot)
    double ms = 0.0;    // weight layers + IK per frame
    uint64_t twitchOver = 0; // frames past the twitch limits (task 122b)
};

// The starter player's body on a scripted run: idle, walk, stop, a
// quarter turn on the spot, a run with a reversal, stop. Locomotion's
// speeds and rates (walk 1.6, run 3.6 m/s; 16 / 20 m/s^2; 600 deg/s).
WalkResult walk(bool weight) {
    khy::AnimationSet set(ual());
    khy::AnimPlayer player(set);
    player.inertialization.byDefault = weight;
    // With the weight on, the mixer plays at the rate its clips' own
    // strides cover the ground, as the starter player does (task 122b,
    // PlayerBody::strideRate); off, at speed 1 (the look before).
    const float walkAt = 1.6f, jogAt = 3.6f, sprintAt = 6.2f;
    const float strideWalk = khy::clipStrideSpeed(ual(), set, set.find("Walk_Loop")), strideJog = khy::clipStrideSpeed(ual(), set, set.find("Jog_Fwd_Loop"));
    auto rateFor = [&](float v) {
        if (!weight || strideWalk <= 0.3f || strideJog <= 0.3f || v <= 0.0f) return 1.0f;
        if (v <= walkAt) {
            const float t = v / walkAt;
            return std::clamp(1.0f + (walkAt / strideWalk - 1.0f) * (t * t * (3.0f - 2.0f * t)), 0.5f, 2.0f);
        }
        const float t = std::clamp((v - walkAt) / (jogAt - walkAt), 0.0f, 1.0f);
        return std::clamp(v / (strideWalk + (strideJog - strideWalk) * t), 1.0f, 2.0f);
    };
    khy::AnimState* move =
        player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", walkAt }, { "Jog_Fwd_Loop", jogAt }, { "Sprint_Loop", sprintAt } });
    khy::AnimPlay now;
    now.fade = 0.0f;
    player.play(*move, now);
    khy::CharacterIk ik(ual(), &ual());
    ik.settings().footLock.on = ik.settings().turn.on = ik.settings().settle.on = weight;
    ik.settings().measure = true;
    khy::PosePopDetector pops;
    khy::TwitchMeter twitch(ual());
    const glm::vec3 fwd = khy::modelForward(ual());
    const float modelYaw = glm::degrees(std::atan2(fwd.x, fwd.z)); // the model faces +Z at yaw 0 after this
    const float dt = 1.0f / 60.0f;
    glm::vec3 pos(0.0f);
    float speed = 0.0f, facing = 0.0f; // facing: yaw about +Y, 0 = +Z
    WalkResult r;
    bool wasStepping[2] = { false, false };
    for (int f = 0; f < 60 * 10; ++f) {
        const float t = float(f) * dt;
        // The script: what the stick asks for.
        float want = 0.0f, dir = 0.0f;
        if (t >= 1.0f && t < 3.0f) want = 1.6f;
        if (t >= 4.0f && t < 5.0f) dir = 90.0f; // standing, turn to the left
        if (t >= 5.0f) dir = 90.0f;
        if (t >= 5.5f && t < 8.0f) want = 3.6f;
        if (t >= 6.8f && t < 8.0f) dir = -90.0f; // reverse while running
        // Locomotion, simply: the speed eases to the stick, the facing turns to it.
        const float rate = want > speed ? 16.0f : 20.0f;
        speed = want > speed ? std::min(want, speed + rate * dt) : std::max(want, speed - rate * dt);
        float turn = dir - facing;
        while (turn > 180.0f) turn -= 360.0f;
        while (turn < -180.0f) turn += 360.0f;
        facing += std::clamp(turn, -600.0f * dt, 600.0f * dt);
        const glm::vec3 heading(std::sin(glm::radians(facing)), 0.0f, std::cos(glm::radians(facing)));
        const glm::vec3 velocity = heading * speed;
        pos += velocity * dt;

        const float hips = ik.turnTo(facing, dt);
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), pos), glm::radians(hips - modelYaw), glm::vec3(0, 1, 0));
        move->setParameter(speed);
        move->speed = rateFor(speed);
        player.update(dt);
        Pose p = player.pose();
        const Pose clip = p;
        const auto before = std::chrono::steady_clock::now();
        ik.apply(ual(), p, toWorld, floor0, velocity, dt);
        r.ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
        pops.feed(p, dt, &clip);
        {
            const uint64_t was = twitch.framesOver();
            twitch.feed(ual(), clip, p, dt, toWorld);
            if (std::getenv("KHY_DBG_TWITCH") && twitch.framesOver() != was)
                std::printf("[ weight ] %s twitch at %.2f s (speed %.1f)\n", weight ? "on" : "off", double(t), double(speed));
        }
        for (int s = 0; s < 2; ++s) {
            const bool st = ik.footStepping(static_cast<khy::CharacterIk::Side>(s));
            if (st && !wasStepping[s]) ++r.steps;
            wasStepping[s] = st;
        }
    }
    r.slide = ik.footSlide();
    for (const khy::PosePopDetector::Pop& p : pops.pops())
        std::printf("[ weight ] %s pop: frame %llu (%.2f s), %s turned %.0f degrees%s\n", weight ? "on" : "off", static_cast<unsigned long long>(p.frame),
                    double(p.frame) / 60.0, ual().bones[static_cast<size_t>(p.bone)].name.c_str(), double(p.degrees),
                    p.inClip ? " (the clip does it too)" : " (made after the clip)");
    if (std::getenv("KHY_DBG_TWITCH"))
        for (const khy::TwitchMeter::Joint& j : twitch.report())
            std::printf("[ weight ] %s twitch %s: %.2f m/s, %.1f m/s^2 (frame %llu), over %llu/%llu\n", weight ? "on" : "off", j.name.c_str(), double(j.worstSpeed),
                        double(j.worstAccel), static_cast<unsigned long long>(j.worstFrame), static_cast<unsigned long long>(j.overSpeed),
                        static_cast<unsigned long long>(j.overAccel));
    r.twitchOver = twitch.framesOver();
    r.pops = pops.popCount();
    r.added = pops.addedCount();
    r.popsPerMinute = pops.popsPerMinute();
    r.ms /= 600.0;
    return r;
}

} // namespace

TEST(AnimationWeight, PlantedFeetStayPutOnAWalkStopTurnAndRun) {
    NEED_UAL();
    const WalkResult off = walk(false), on = walk(true);
    for (const auto& [name, r] : { std::pair{ "off", off }, { "on", on } })
        std::printf("[ weight ] %s: %d plants, foot slide %.2f cm mean, %.2f cm worst, %.1f cm in all; %llu pops (%llu made after the clip, %.1f a minute); %d steps on the "
                    "spot; %llu of 600 frames past the twitch limits; %.3f ms a frame (IK + weight)\n",
                    name, r.slide.steps, r.slide.meanCm, r.slide.worstCm, r.slide.totalCm, static_cast<unsigned long long>(r.pops), static_cast<unsigned long long>(r.added), r.popsPerMinute,
                    r.steps, static_cast<unsigned long long>(r.twitchOver), r.ms);
    ASSERT_GT(off.slide.steps, 3);
    ASSERT_GT(on.slide.steps, 3);
    // Locked feet slide far less, and never far. (Since task 122b the slide
    // is measured at the ball of the foot, the point that stays on the
    // ground: the ankle hid the toes dragging back through each push-off.
    // On that measure the code before 122b slides 5.6 cm a plant, 12.8 cm at
    // worst on this run; most of what is left is the jog, whose clip covers
    // 5.9 m/s and is never played slower than it was made. The walk alone:
    // MotionLimits.TheStandingFootStaysPutUntilTheOtherTakesTheWeight.)
    EXPECT_LT(on.slide.meanCm, off.slide.meanCm * 0.2);
    EXPECT_LT(on.slide.meanCm, 5.0);
    // G119 round 3 (FootLock::sideSlack): on a sharp turn going at pace a held foot slides sideways with the body instead
    // of splaying the legs; the 180-degree reverse at a run here slides one 23.6 cm (12.3 before). Kees judges it on the PC.
    EXPECT_LT(on.slide.worstCm, 25.0);
    // Turning on the spot takes steps instead of spinning on planted feet.
    EXPECT_GE(on.steps, 1);
    // No joint snaps that the clip itself doesn't have (UAL's jog bends the
    // knee about 30 degrees between some key frames: that one is the clip's).
    EXPECT_EQ(on.added, 0u);
    // Cheap: well under a tenth of a millisecond against a 16.7 ms frame in an
    // optimised build. An unoptimised (Debug) build runs the same code about
    // ten times slower (1.1 to 1.3 ms in the cloud), so it gets its own limit:
    // it still catches a slowdown of several times, not the build type.
#ifdef NDEBUG
    constexpr double kMaxMs = 0.5;
#else
    constexpr double kMaxMs = 4.0;
#endif
    EXPECT_LT(on.ms, kMaxMs * khy_test::machineSlownessNow(khy_test::kReferenceLoopMs)); // room on a loaded machine
}

// G119 (Kees 2026-11-26: "if you try to spin around very fast, you see the legs ... crossing and sticking or staying
// behind"): standing, the facing whips round a full turn in 0.4 s (a stick flick, a camera spin). The hips turn first,
// the feet step round after them one at a time at their own pace, and the legs never cross or trail: the left foot stays
// on the body's left, the feet's line stays across the hips, one foot is always down.
// G119 round 2 (Kees 2026-11-28, KD, CB and the destruction demo): tapping W, A, S, D in turn or spinning the stick
// WHILE walking still turned the legs into noodles. The same measures as the standing spin, with the body moving the
// way it faces at a walk, the facing jumping a quarter turn every 0.15 s and then a stick spin.
namespace {
// G119 rounds 2 and 3 (Kees 2026-11-28; the PC tape: Kreative Destruction, W A S D tapped every 0.15 s, at a walk with
// Alt and at its run): the body moves as khy::Locomotion moves it, the clips blend as KD's PlayerBody blends them (idle,
// walk, jog, sprint at their stride speeds), and the legs are measured where the PC pictures showed them wrong: the
// feet AND the knees crossing over, and a knee bending off to the side of the hips (the noodle).
struct TurnLegs {
    float footCross = 1.0f, kneeCross = 1.0f, kneeOff = 0.0f, footWide = 0.0f;
    int footFrames = 0, kneeFrames = 0, bothStepping = 0;
    // Gate 21 (G119: 0.329 m in pattern 3/5 at a run with the floor on and off alike): the clip's own feet across its own hips
    // at the widest frame, and the widest frame itself (s, speed, which feet step), so the PC run says who widens the stance.
    float clipWide = 0.0f, clipAtWidest = 0.0f, wideAt = 0.0f, wideSpeed = 0.0f;
    int wideSteps = 0;
};
TurnLegs fastTurnLegs(float wantSpeed, bool keys, int pattern = 0, float sideFloor = -1.0f) {
    TurnLegs r;
    khy::AnimationSet set(ual());
    khy::AnimPlayer player(set);
    const float walkAt = khy::clipStrideSpeed(ual(), set, set.find("Walk_Loop"));
    const float jogAt = khy::clipStrideSpeed(ual(), set, set.find("Jog_Fwd_Loop"));
    const float sprintAt = khy::clipStrideSpeed(ual(), set, set.find("Sprint_Loop"));
    khy::AnimState* move = player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", walkAt }, { "Jog_Fwd_Loop", jogAt }, { "Sprint_Loop", sprintAt } });
    khy::AnimPlay now;
    now.fade = 0.0f;
    player.play(*move, now);
    khy::CharacterIk ik(ual(), &ual());
    if (sideFloor >= 0.0f) ik.settings().footLock.sideFloor = sideFloor; // G119 round 4: 0 = before
    const glm::vec3 fwd = khy::modelForward(ual());
    const float modelYaw = glm::degrees(std::atan2(fwd.x, fwd.z));
    const int footL = bone("foot_l"), footR = bone("foot_r"), thighL = bone("thigh_l"), thighR = bone("thigh_r"), calfL = bone("calf_l"), calfR = bone("calf_r");
    const khy::Locomotion::Settings loco;
    auto wrapDeg = [](float a) { return a - 360.0f * std::floor((a + 180.0f) / 360.0f); };
    const float dt = 1.0f / 60.0f;
    float wish = 0.0f, moveDir = 0.0f, facing = 0.0f, speed = wantSpeed;
    glm::vec3 at0(0.0f);
    for (int f = 0; f < 60 * 6; ++f) {
        const float t = float(f) * dt;
        if (keys) {
            if (t >= 1.0f && t < 4.6f && f % 9 == 0) {
                const int k = f / 9;
                if (pattern == 0) wish += 90.0f;                     // W, D, S, A, W... a key every 0.15 s
                else if (pattern == 1) wish -= 90.0f;                // W, A, S, D: the other way round
                else if (pattern == 2) wish += 180.0f;               // W, S, W, S: straight back
                else if (pattern == 3) wish += (k % 2 ? 90.0f : -90.0f); // W, D, W, D: zig-zag
                else if (pattern == 4) wish += (k % 4 < 2 ? 90.0f : 180.0f);
            }
            if (pattern >= 5 && t >= 1.0f && t < 4.6f) {             // a person's taps: a gap with no key between some
                const int k = f / 9;
                if (f % 9 == 0) wish += (k % 3 == 0 ? 180.0f : 90.0f);
            }
        } else if (t >= 1.0f && t < 4.6f) {
            wish += 900.0f * dt;                                     // the stick spun round
        }
        const float diff = wrapDeg(wish - moveDir);
        moveDir += std::clamp(diff, -loco.turnRate * dt, loco.turnRate * dt);
        const bool gap = pattern >= 5 && t >= 1.0f && t < 4.6f && f % 18 >= 12; // no key held: slowing to a stop
        const float target = gap ? 0.0f : std::abs(diff) > loco.turnSlowAngle ? wantSpeed * loco.turnSpeedFactor : wantSpeed;
        const float rate = (target > speed ? loco.acceleration : loco.deceleration) * dt;
        speed += std::clamp(target - speed, -rate, rate);
        facing += std::clamp(wrapDeg(moveDir - facing), -900.0f * dt, 900.0f * dt);
        const float hips = ik.turnTo(facing, dt);
        const float rad = glm::radians(moveDir);
        const glm::vec3 vel = speed * glm::vec3(std::sin(rad), 0.0f, std::cos(rad));
        at0 += vel * dt;
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), at0), glm::radians(hips - modelYaw), glm::vec3(0, 1, 0));
        move->setParameter(speed);
        player.update(dt);
        Pose p = player.pose();
        auto level = [](glm::vec3 v) { v.y = 0.0f; return v; };
        float clipFeet = 0.0f; // the clip's feet across the clip's hips, before the IK
        {
            const std::vector<glm::mat4> c = khy::poseToModel(ual(), p);
            auto cp = [&](int b) { return glm::vec3(c[static_cast<size_t>(b)][3]); };
            const glm::vec3 l = level(cp(thighL) - cp(thighR));
            if (glm::length(l) > 1e-4f) clipFeet = glm::dot(level(cp(footL) - cp(footR)), glm::normalize(l));
        }
        ik.apply(ual(), p, toWorld, floor0, vel, dt);
        const std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
        auto wp = [&](int b) { return glm::vec3(toWorld * glm::vec4(glm::vec3(w[static_cast<size_t>(b)][3]), 1.0f)); };
        const glm::vec3 hipsLeft = glm::normalize(level(wp(thighL) - wp(thighR)));
        const glm::vec3 hipsFwd(-hipsLeft.z, 0.0f, hipsLeft.x);
        const float feet = glm::dot(level(wp(footL) - wp(footR)), hipsLeft), knees = glm::dot(level(wp(calfL) - wp(calfR)), hipsLeft);
        const bool s0 = ik.footStepping(khy::CharacterIk::Left), s1 = ik.footStepping(khy::CharacterIk::Right);
        if (t < 1.0f) continue;
        r.footCross = std::min(r.footCross, feet);
        if (speed >= 0.8f) { // going somewhere (a stop's stance is its own)
            r.clipWide = std::max(r.clipWide, clipFeet);
            if (feet > r.footWide) {
                r.footWide = feet;
                r.clipAtWidest = clipFeet;
                r.wideAt = t;
                r.wideSpeed = speed;
                r.wideSteps = (s0 ? 10 : 0) + (s1 ? 1 : 0);
            }
        }
        r.kneeCross = std::min(r.kneeCross, knees);
        r.footFrames += feet < 0.0f;
        r.kneeFrames += knees < 0.0f;
        r.bothStepping += s0 && s1;
        // Each knee's bend: from the line hip-ankle out to the knee, level; it should point the way the hips face.
        float off[2] = { 0.0f, 0.0f };
        for (int i = 0; i < 2; ++i) {
            const glm::vec3 hip = wp(i ? thighR : thighL), knee = wp(i ? calfR : calfL), ankle = wp(i ? footR : footL);
            const glm::vec3 bend = level(knee - 0.5f * (hip + ankle));
            if (glm::length(bend) < 0.03f) continue; // a straight leg has no bend to point
            off[i] = glm::degrees(std::acos(std::clamp(glm::dot(glm::normalize(bend), hipsFwd), -1.0f, 1.0f)));
            r.kneeOff = std::max(r.kneeOff, off[i]);
        }
        if (std::getenv("KHY_DBG_SPIN"))
            std::printf("[ legs ] %.2f s facing %.0f hips %.0f speed %.1f steps %d%d feet %.2f knees %.2f knee off %.0f %.0f\n", double(t), double(facing), double(hips),
                        double(speed), s0, s1, double(feet), double(knees), double(off[0]), double(off[1]));
    }
    return r;
}
} // namespace

TEST(AnimationWeight, FastTurnsWhileWalkingStepRoundWithoutCrossingTheLegs) {
    NEED_UAL();
    struct Case {
        const char* name;
        float speed;
        bool keys;
        int pattern;
    };
    // pattern: 0 W D S A, 1 W A S D (the PC tape's order), 2 W S, 3 W D zig-zag, 4 quarter and half turns, 5 with gaps.
    for (const Case c : { Case{ "walk (Alt), keys W D S A", 1.6f, true, 0 }, Case{ "run, keys W D S A", 3.6f, true, 0 }, Case{ "walk (Alt), keys W A S D", 1.6f, true, 1 },
                          Case{ "run, keys W A S D", 3.6f, true, 1 }, Case{ "walk, keys W S", 1.6f, true, 2 }, Case{ "walk, zig-zag", 1.6f, true, 3 },
                          Case{ "walk, keys with gaps", 1.6f, true, 5 }, Case{ "walk, stick spun", 1.6f, false, 0 }, Case{ "run, stick spun", 3.6f, false, 0 } }) {
        const TurnLegs r = fastTurnLegs(c.speed, c.keys, c.pattern);
        std::printf("[ walkturn ] %s: feet cross %.2f m (%d frames), widest %.2f m, knees cross %.2f m (%d frames), a knee at most %.0f degrees off the hips' forward, both stepping %d frames\n",
                    c.name, double(r.footCross), r.footFrames, double(r.footWide), double(r.kneeCross), r.kneeFrames, double(r.kneeOff), r.bothStepping);
        EXPECT_GT(r.footCross, -0.02f) << c.name << ": the feet crossed";
        EXPECT_GT(r.kneeCross, -0.02f) << c.name << ": the knees crossed";
        EXPECT_LT(r.kneeOff, 60.0f) << c.name << ": a knee bent off to the side (the noodle leg)";
        // G119 round 3: the PC tape's stance went 0.07 to 0.42 m wide (the clip's: 0.16); held feet keep near the clip's side to side.
        EXPECT_LT(r.footWide, 0.30f) << c.name << ": the stance splayed";
    }
}

// G119 round 4 (destruction_demo 9f0c6592f, W D S A every 0.1 s): a foot not held never goes nearer the hips' middle than
// FootLock::sideFloor while moving. Against the same runs with it off: never more frames with the feet or knees crossed, and the
// nearest the feet came to crossing no nearer.
TEST(AnimationWeight, AFootNotHeldKeepsToItsOwnSideOnFastTurns) {
    NEED_UAL();
    for (const int pattern : { 0, 1, 3, 5 })
        for (const float speed : { 1.6f, 3.6f }) {
            const TurnLegs off = fastTurnLegs(speed, true, pattern, 0.0f), on = fastTurnLegs(speed, true, pattern);
            std::printf("[ legside ] pattern %d at %.1f m/s: feet cross %.3f -> %.3f m (%d -> %d frames), knees %.3f -> %.3f m (%d -> %d frames)\n", pattern,
                        double(speed), double(off.footCross), double(on.footCross), off.footFrames, on.footFrames, double(off.kneeCross),
                        double(on.kneeCross), off.kneeFrames, on.kneeFrames);
            EXPECT_LE(on.footFrames, off.footFrames) << pattern << " " << speed;
            EXPECT_LE(on.kneeFrames, off.kneeFrames) << pattern << " " << speed;
            EXPECT_GE(on.footCross, off.footCross - 0.005f) << pattern << " " << speed;
            // (gate 18: a run in pattern 3 or 5 is 0.33 wide with the floor; the clip alone may be as wide: no wider than without it)
            EXPECT_LE(on.footWide, std::max(0.30f, off.footWide + 0.005f)) << "no splay from the floor";
            // G119 r7: no wider than the clip's own widest by more than both feet's slack (gate 23: 0.329 against the clip's 0.209)
            EXPECT_LE(on.footWide, std::max(0.30f, on.clipWide + 0.10f)) << pattern << " " << speed << ": the stance splayed past the clip's";
            std::printf("[ legside ] widest %.3f -> %.3f m; at the widest (floor on) %.2f s, %.2f m/s, stepping L%d R%d, the clip's feet there %.3f m; "
                        "the clip's own widest %.3f m\n",
                        double(off.footWide), double(on.footWide), double(on.wideAt), double(on.wideSpeed), on.wideSteps / 10, on.wideSteps % 10,
                        double(on.clipAtWidest), double(on.clipWide));
        }
}

TEST(AnimationWeight, AFastSpinStepsRoundWithoutCrossingTheLegs) {
    NEED_UAL();
    khy::AnimationSet set(ual());
    khy::AnimPlayer player(set);
    khy::AnimState* idle = player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", 1.6f } });
    khy::AnimPlay now;
    now.fade = 0.0f;
    player.play(*idle, now);
    khy::CharacterIk ik(ual(), &ual());
    const glm::vec3 fwd = khy::modelForward(ual());
    const float modelYaw = glm::degrees(std::atan2(fwd.x, fwd.z));
    const int footL = bone("foot_l"), footR = bone("foot_r"), thighL = bone("thigh_l"), thighR = bone("thigh_r");
    ASSERT_GE(footL, 0);
    ASSERT_GE(thighR, 0);
    const float dt = 1.0f / 60.0f;
    float facing = 0.0f, worstCross = 1.0f, worstTwist = 0.0f, endGap = 0.0f;
    int bothStepping = 0, steps = 0;
    bool was[2] = { false, false };
    for (int f = 0; f < 60 * 5; ++f) {
        const float t = float(f) * dt;
        if (t >= 1.0f && t < 1.4f) facing += 900.0f * dt; // 360 degrees in 0.4 s
        const float hips = ik.turnTo(facing, dt);
        const glm::mat4 toWorld = glm::rotate(glm::mat4(1.0f), glm::radians(hips - modelYaw), glm::vec3(0, 1, 0));
        idle->setParameter(0.0f);
        player.update(dt);
        Pose p = player.pose();
        ik.apply(ual(), p, toWorld, floor0, glm::vec3(0.0f), dt);
        const std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
        auto at = [&](int b) { return glm::vec3(toWorld * glm::vec4(glm::vec3(w[static_cast<size_t>(b)][3]), 1.0f)); };
        // The hips' own left (from the right thigh to the left one) and the feet's line, level.
        glm::vec3 hipsLeft = at(thighL) - at(thighR), feet = at(footL) - at(footR);
        hipsLeft.y = feet.y = 0.0f;
        hipsLeft = glm::normalize(hipsLeft);
        const float across = glm::dot(feet, hipsLeft); // m: the left foot this far to the hips' left of the right one
        worstCross = std::min(worstCross, across);
        if (glm::length(feet) > 0.05f)
            worstTwist = std::max(worstTwist, glm::degrees(std::acos(std::clamp(across / glm::length(feet), -1.0f, 1.0f))));
        const bool s0 = ik.footStepping(khy::CharacterIk::Left), s1 = ik.footStepping(khy::CharacterIk::Right);
        if (s0 && s1) ++bothStepping;
        for (int s = 0; s < 2; ++s) {
            const bool st = s == 0 ? s0 : s1;
            if (st && !was[s]) ++steps;
            was[s] = st;
        }
        if (std::getenv("KHY_DBG_SPIN"))
            std::printf("[ spin ] %.2f s facing %.0f hips %.0f steps %d%d across %.2f\n", double(t), double(facing), double(hips), s0, s1, double(across));
        float g = hips - facing;
        while (g > 180.0f) g -= 360.0f;
        while (g < -180.0f) g += 360.0f;
        endGap = std::abs(g);
    }
    std::printf("[ spin ] %d steps; left foot at least %.2f m to the hips' left; feet line at most %.0f degrees off the hips; "
                "both stepping %d frames; hips %.0f degrees off the facing at the end\n",
                steps, double(worstCross), double(worstTwist), bothStepping, double(endGap));
    EXPECT_GE(steps, 4) << "a full turn takes steps";
    EXPECT_GT(worstCross, 0.0f) << "the legs crossed";
    // (The hips lead the feet by up to TurnOrder::overFeet, 30 degrees, on top of the stance's own angle: 68 measured; 75 at
    // the 40 degrees before G272, where turning about at the top of the stairs fell.)
    EXPECT_LT(worstTwist, 72.0f) << "the feet stayed behind the hips";
    EXPECT_EQ(bothStepping, 0) << "one foot at a time";
    EXPECT_LT(endGap, 10.0f) << "the body caught up with the facing";
}

// G272 (the stairs proof n109, 2026-12-08): two falls the balance rules let through.
//  - Turned about from standing and off at once (the proof's "run up" from the foot of the flight): the hips turned at the
//    standing pace (TurnOrder::standingSpeed, held 0.4 s after standing) and were still 70 degrees off the way the body ran
//    0.25 s later; the legs stepped across the hips and the feet crossed 3-4 cm. Faster than FootLock::sideSlackSpeed the
//    standing pace no longer holds: the hips catch up with the way the body goes.
//  - Stopped from a walk on the top landing: the last step landed 19-20 cm ahead and the body stood behind both feet, the
//    centre of mass 4-8 cm behind the soles. Standing with both feet ahead, the one more than Balance::aheadMax ahead steps
//    back under the body.
namespace {
// From standing facing +z, turned about and off at `speed` as Locomotion does it (turn on the spot to turnOnSpotAngle, then
// the wished way at once, the facing following at 900 deg/s). Returns the hips' largest gap to the way the body goes, in
// degrees, from 0.25 s after it passed 1 m/s; and the feet's least distance apart across the hips (below 0: crossed).
struct TurnAbout {
    float hipsGap = 0.0f;
    float footCross = 1.0f;
};
TurnAbout turnAbout(float speed, float sideSlackSpeed) {
    khy::AnimationSet set(ual());
    khy::AnimPlayer player(set);
    const float walkAt = khy::clipStrideSpeed(ual(), set, set.find("Walk_Loop"));
    const float jogAt = khy::clipStrideSpeed(ual(), set, set.find("Jog_Fwd_Loop"));
    khy::AnimState* move = player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", walkAt }, { "Jog_Fwd_Loop", jogAt } });
    khy::AnimPlay now;
    now.fade = 0.0f;
    player.play(*move, now);
    khy::CharacterIk ik(ual(), &ual());
    ik.settings().footLock.sideSlackSpeed = sideSlackSpeed;
    const glm::vec3 fwd = khy::modelForward(ual());
    const float modelYaw = glm::degrees(std::atan2(fwd.x, fwd.z));
    const int footL = bone("foot_l"), footR = bone("foot_r"), thighL = bone("thigh_l"), thighR = bone("thigh_r");
    const khy::Locomotion::Settings loco;
    auto wrapDeg = [](float a) { return a - 360.0f * std::floor((a + 180.0f) / 360.0f); };
    const float dt = 1.0f / 60.0f, wish = 180.0f;
    float moveDir = 0.0f, facing = 0.0f, v = 0.0f, fastFor = -1.0f;
    glm::vec3 at(0.0f);
    TurnAbout r;
    for (int f = 0; f < 60 * 3; ++f) {
        const float t = float(f) * dt;
        float want = t >= 1.0f ? speed : 0.0f;
        if (t >= 1.0f && v < 0.2f) {
            moveDir = wish;
            if (std::abs(wrapDeg(wish - facing)) > loco.turnOnSpotAngle) {
                want = 0.0f;
                facing += std::clamp(wrapDeg(wish - facing), -loco.turnOnSpotRate * dt, loco.turnOnSpotRate * dt);
            }
        }
        v += std::clamp(want - v, -loco.deceleration * dt, loco.acceleration * dt);
        if (v > 0.2f) facing += std::clamp(wrapDeg(moveDir - facing), -900.0f * dt, 900.0f * dt);
        const float hips = ik.turnTo(facing, dt);
        const glm::vec3 vel = v * glm::vec3(std::sin(glm::radians(moveDir)), 0.0f, std::cos(glm::radians(moveDir)));
        at += vel * dt;
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), at), glm::radians(hips - modelYaw), glm::vec3(0, 1, 0));
        move->setParameter(v);
        player.update(dt);
        Pose p = player.pose();
        ik.apply(ual(), p, toWorld, floor0, vel, dt);
        if (v > 1.0f && fastFor < 0.0f) fastFor = 0.0f;
        if (fastFor >= 0.0f) fastFor += dt;
        if (fastFor > 0.25f) r.hipsGap = std::max(r.hipsGap, std::abs(wrapDeg(hips - moveDir)));
        if (t >= 1.0f) {
            const std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
            auto wp = [&](int b) { glm::vec3 q(toWorld * glm::vec4(glm::vec3(w[static_cast<size_t>(b)][3]), 1.0f)); q.y = 0.0f; return q; };
            r.footCross = std::min(r.footCross, glm::dot(wp(footL) - wp(footR), glm::normalize(wp(thighL) - wp(thighR))));
        }
    }
    return r;
}

// Standing a second, then the body put `back` m behind where it stood (a stop that left the feet ahead of it), standing on.
// Returns how far ahead of the pelvis the further foot stands a second later, by the ankles.
float standBehindTheFeet(float back, float aheadMax) {
    khy::AnimationSet set(ual());
    khy::AnimPlayer player(set);
    khy::AnimState* move = player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", 1.6f } });
    khy::AnimPlay now;
    now.fade = 0.0f;
    player.play(*move, now);
    khy::CharacterIk ik(ual(), &ual());
    ik.settings().balance.aheadMax = aheadMax;
    const glm::vec3 fwd = khy::modelForward(ual());
    const float modelYaw = glm::degrees(std::atan2(fwd.x, fwd.z));
    const int foot[2] = { bone("foot_l"), bone("foot_r") }, pelvis = bone("pelvis");
    const float dt = 1.0f / 60.0f;
    float further = -1.0f;
    for (int f = 0; f < 60 * 3; ++f) {
        const float t = float(f) * dt;
        const glm::vec3 at(0.0f, 0.0f, t >= 1.0f ? -back : 0.0f);
        const float hips = ik.turnTo(0.0f, dt);
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), at), glm::radians(hips - modelYaw), glm::vec3(0, 1, 0));
        move->setParameter(0.0f);
        player.update(dt);
        Pose p = player.pose();
        ik.apply(ual(), p, toWorld, floor0, glm::vec3(0.0f), dt);
        if (t >= 2.0f) {
            const std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
            auto z = [&](int b) { return (toWorld * glm::vec4(glm::vec3(w[static_cast<size_t>(b)][3]), 1.0f)).z; };
            further = std::max(z(foot[0]), z(foot[1])) - z(pelvis);
        }
    }
    return further;
}
} // namespace

TEST(AnimationWeight, TurnedAboutAndOffAtOnceTheHipsCatchUpAndTheLegsDoNotCross) {
    NEED_UAL();
    const float slack = khy::CharacterIk::Settings{}.footLock.sideSlackSpeed;
    for (const float speed : { 1.5f, 3.6f }) {
        const TurnAbout now = turnAbout(speed, slack), held = turnAbout(speed, 1e3f);
        std::printf("[ turnabout ] off at %.1f m/s: hips at most %.0f degrees off the way the body goes from 0.25 s after 1 m/s, feet %.2f m apart at the least "
                    "(hips held to the standing pace: %.0f degrees, %.2f m)\n",
                    double(speed), double(now.hipsGap), double(now.footCross), double(held.hipsGap), double(held.footCross));
        EXPECT_LT(now.hipsGap, held.hipsGap) << speed;
        EXPECT_LT(now.hipsGap, 30.0f) << speed << ": the hips trail the run";
        EXPECT_GT(now.footCross, 0.0f) << speed << ": the feet crossed";
    }
}

TEST(AnimationWeight, StandingWithBothFeetAheadOneStepsBackUnderTheBody) {
    NEED_UAL();
    const float aheadMax = khy::CharacterIk::Settings{}.balance.aheadMax;
    const float now = standBehindTheFeet(0.19f, aheadMax), without = standBehindTheFeet(0.19f, 10.0f);
    std::printf("[ stand ] the body put 19 cm behind its feet: a second later the further foot %.2f m ahead of the pelvis (without the rule %.2f m)\n",
                double(now), double(without));
    EXPECT_GT(without, aheadMax) << "the case: a foot well ahead, the other not behind";
    EXPECT_LT(now, aheadMax) << "the foot ahead did not step back under the body";
}

TEST(AnimationWeight, AStandingStepWithTheOtherFootAheadLandsNoFurtherAheadThanThePelvis) {
    // G272 (the stairs proof n109 at 25.70 s, 60 fps): standing at the top, the right foot 12 cm ahead of the centre of mass,
    // the left stepped to the clip's spot under the capsule, 10 cm ahead of the drawn pelvis: both feet ahead, it fell.
    const glm::vec3 pelvis(0.0f, 1.0f, 0.0f), heading(0.0f, 0.0f, 1.0f);
    const glm::vec3 to(0.1f, 0.1f, 0.16f); // the step's ankle spot, 16 cm ahead of the pelvis
    EXPECT_NEAR(khy::balance::standStepBack(to, pelvis, heading, 0.12f, 0.18f), 0.16f, 1e-6f) << "to the pelvis's level";
    EXPECT_NEAR(khy::balance::standStepBack(to, pelvis, heading, 0.12f, 0.10f), 0.10f, 1e-6f) << "no more than maxBack";
    EXPECT_EQ(khy::balance::standStepBack(to, pelvis, heading, -0.05f, 0.18f), 0.0f) << "the other foot behind: the feet straddle already";
    EXPECT_EQ(khy::balance::standStepBack(glm::vec3(0.0f, 0.1f, -0.1f), pelvis, heading, 0.12f, 0.18f), 0.0f) << "a step behind the pelvis stays";
    EXPECT_NEAR(khy::balance::standStepBack(glm::vec3(0.16f, 0.1f, 0.0f), pelvis, glm::vec3(1.0f, 0.0f, 0.0f), 0.3f, 0.18f), 0.16f, 1e-6f)
        << "along the heading, whichever way it faces";
}
