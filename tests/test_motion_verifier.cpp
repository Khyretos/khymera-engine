// The procedural animation verifier (khy/MotionVerifier.h, Kees 2026-11-23: "hardening by testing").
// First each check on a pose made wrong on purpose, then the engine's own scenarios: the kerb, the
// run start, carrying, stairs.
#include "khy/AnimRig.h"
#include "khy/MotionVerifier.h"
#include "khy/Parse.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdio>
#include <filesystem>

namespace {

const khy::ModelData& ual() {
    static const khy::ModelData m = [] {
        namespace fs = std::filesystem;
        const fs::path p = fs::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
        return fs::exists(p) ? khy::loadModel(p.string()) : khy::ModelData{};
    }();
    return m;
}

int bone(const char* name) {
    for (size_t b = 0; b < ual().bones.size(); ++b)
        if (khy::canonicalBoneName(ual().bones[b].name) == name) return static_cast<int>(b);
    return -1;
}

khy::Pose restPose() {
    khy::Pose p(ual().bones.size());
    for (size_t b = 0; b < p.size(); ++b) {
        const glm::mat4& m = ual().bones[b].localRest;
        p[b].t = glm::vec3(m[3]);
        glm::mat3 r(m);
        for (int k = 0; k < 3; ++k) r[k] = glm::normalize(r[k]);
        p[b].r = glm::normalize(glm::quat_cast(r));
    }
    return p;
}

// The rest pose stood on flat ground at the origin, the feet down.
khy::MotionVerifier::Frame standing(const khy::Pose& p) {
    khy::MotionVerifier::Frame f;
    f.pose = &p;
    f.feetDown = 3;
    f.context = "test";
    return f;
}

bool has(const khy::MotionVerifier::Report& r, khy::MotionVerifier::Kind k, const char* part = nullptr) {
    for (const auto& v : r.violations)
        if (v.kind == k && (!part || v.part.find(part) != std::string::npos)) return true;
    return false;
}

} // namespace

TEST(MotionVerifier, EachCheckFindsWhatItIsFor) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    using K = khy::MotionVerifier::Kind;
    const khy::Pose rest = restPose();
    {
        khy::MotionVerifier v(ual(), &ual());
        v.feed(standing(rest));
        const auto r = v.report();
        std::printf("[ verify ] rest pose: %s\n", r.text().c_str());
        // (The rest pose is a T or A pose: its arms may be out, but nothing is past a limit.)
        EXPECT_FALSE(has(r, K::Joint)) << r.text();
        EXPECT_FALSE(has(r, K::Airborne));
    }
    {
        // A knee bent the wrong way: the shin turned 40 degrees forward of straight.
        const khy::Pose& p = rest;
        const int calf = bone("calf_r");
        ASSERT_GE(calf, 0);
        const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), khy::modelForward(ual())));
        // In the calf's parent space: turn about the body's side axis so the ankle goes forward.
        const std::vector<glm::mat4> m = khy::poseToModel(ual(), p);
        const glm::mat3 parent(m[size_t(ual().bones[size_t(calf)].parent)]);
        const glm::vec3 axisLocal = glm::normalize(glm::inverse(parent) * side);
        for (float sign : { 1.0f, -1.0f }) {
            khy::Pose q = p;
            q[size_t(calf)].r = glm::normalize(glm::angleAxis(glm::radians(40.0f * sign), axisLocal) * q[size_t(calf)].r);
            const glm::vec3 ankle(khy::poseToModel(ual(), q)[size_t(bone("foot_r"))][3]);
            if (glm::dot(ankle, khy::modelForward(ual())) <= 0.0f) continue; // the ankle went back: a real bend
            khy::MotionVerifier v(ual(), &ual());
            v.feed(standing(q));
            const auto r = v.report();
            std::printf("[ verify ] knee bent backwards: %s\n", r.text().c_str());
            EXPECT_TRUE(has(r, K::Joint, "knee_r bent backwards")) << r.text();
        }
    }
    {
        // A leg held straight back at hip height (what the stair frames showed, 2026-11-24): past the hip's
        // extension, though inside the thigh's 155 degree cone. A leg 20 degrees back (a stride) is fine.
        const int thigh = bone("thigh_r");
        ASSERT_GE(thigh, 0);
        const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), khy::modelForward(ual())));
        const std::vector<glm::mat4> m = khy::poseToModel(ual(), rest);
        const glm::mat3 parent(m[size_t(ual().bones[size_t(thigh)].parent)]);
        const glm::vec3 axisLocal = glm::normalize(glm::inverse(parent) * side);
        int tried = 0;
        for (float sign : { 1.0f, -1.0f }) {
            auto turned = [&](float deg) {
                khy::Pose q = rest;
                q[size_t(thigh)].r = glm::normalize(glm::angleAxis(glm::radians(deg * sign), axisLocal) * q[size_t(thigh)].r);
                return q;
            };
            const khy::Pose back90 = turned(85.0f);
            const glm::vec3 knee(khy::poseToModel(ual(), back90)[size_t(bone("calf_r"))][3]);
            if (glm::dot(knee, khy::modelForward(ual())) >= 0.0f) continue; // the knee went forward: the other way
            ++tried;
            khy::MotionVerifier v(ual(), &ual());
            v.feed(standing(back90));
            const auto r = v.report();
            std::printf("[ verify ] leg straight back: %s\n", r.text().c_str());
            EXPECT_TRUE(has(r, K::Joint, "hip_r stretched back")) << r.text();
            khy::MotionVerifier ok(ual(), &ual());
            ok.feed(standing(turned(20.0f)));
            EXPECT_FALSE(has(ok.report(), K::Joint, "hip_r stretched back")) << ok.report().text();
        }
        EXPECT_EQ(tried, 1);
    }
    {
        // Both feet up at a walk, no jump: no balance.
        khy::MotionVerifier v(ual(), &ual());
        khy::MotionVerifier::Frame f = standing(rest);
        f.feetDown = 0;
        f.velocity = glm::vec3(0, 0, 1.4f);
        v.feed(f);
        EXPECT_TRUE(has(v.report(), K::Airborne));
        // The same in a jump: fine.
        khy::MotionVerifier w(ual(), &ual());
        f.airOk = true;
        w.feed(f);
        EXPECT_FALSE(has(w.report(), K::Airborne));
    }
    {
        // A hand 20 cm off its grip, a foot 30 cm off its target.
        khy::MotionVerifier v(ual(), &ual());
        khy::MotionVerifier::Frame f = standing(rest);
        const glm::vec3 hand(khy::poseToModel(ual(), rest)[size_t(bone("hand_r"))][3]);
        const glm::vec3 foot(khy::poseToModel(ual(), rest)[size_t(bone("foot_l"))][3]);
        f.grips.push_back({ 1, hand + glm::vec3(0.2f, 0, 0), -1.0f, "sledge handle" });
        f.footTargets.push_back({ 0, foot + glm::vec3(0, 0.3f, 0), -1.0f, "ledge" });
        v.feed(f);
        const auto r = v.report();
        std::printf("[ verify ] off grip and target: %s\n", r.text().c_str());
        EXPECT_TRUE(has(r, K::Grip, "hand_r off sledge handle"));
        EXPECT_TRUE(has(r, K::Reach, "foot_l to ledge"));
        EXPECT_NEAR(r.violations[0].worst + r.violations[0].limit, r.violations[0].kind == K::Grip ? 0.2f : 0.3f, 0.01f);
    }
    {
        // Kees 2026-11-26: a hand socketed to a held item must not move on it. The item is moved 5 cm along its
        // handle under a hand that stays put (the hammer gliding through the hand): Socket fails. The item with
        // the wrist on its socket is clean.
        const glm::vec3 hand(khy::poseToModel(ual(), rest)[size_t(bone("hand_r"))][3]);
        const glm::mat4 item = glm::translate(glm::mat4(1.0f), hand + glm::vec3(0.0f, -0.1f, 0.0f));
        const glm::vec3 local(0.0f, 0.1f, 0.0f); // the wrist 10 cm up the handle from the item's origin
        {
            khy::MotionVerifier v(ual(), &ual());
            khy::MotionVerifier::Frame f = standing(rest);
            f.sockets.push_back({ 1, glm::translate(item, glm::vec3(0.0f, 0.05f, 0.0f)), local, -1.0f, "sledgehammer" });
            v.feed(f);
            const auto r = v.report();
            std::printf("[ verify ] hand slid on the item: %s\n", r.text().c_str());
            EXPECT_TRUE(has(r, K::Socket, "hand_r moved on the sledgehammer"));
        }
        {
            khy::MotionVerifier v(ual(), &ual());
            khy::MotionVerifier::Frame f = standing(rest);
            f.sockets.push_back({ 1, item, local, -1.0f, "sledgehammer" });
            v.feed(f);
            EXPECT_FALSE(has(v.report(), K::Socket)) << v.report().text();
        }
    }
    {
        // A held item (a handle) through the chest, held in the right hand.
        khy::MotionVerifier v(ual(), &ual());
        khy::MotionVerifier::Frame f = standing(rest);
        const glm::vec3 chest(khy::poseToModel(ual(), rest)[size_t(bone("spine_03"))][3]);
        f.held.push_back({ chest - khy::modelForward(ual()) * 0.3f, chest + khy::modelForward(ual()) * 0.3f, 0.03f });
        f.heldBy = 1;
        v.feed(f);
        const auto r = v.report();
        EXPECT_TRUE(has(r, K::Overlap, "held item in")) << r.text();
        EXPECT_FALSE(r.pass());
        EXPECT_NE(r.json().find("\"kind\": \"overlap\""), std::string::npos);
        EXPECT_NE(r.violations[0].tune.find("player.hold"), std::string::npos) << "names what to tune";
    }
    {
        // Standing, the trunk bent far forward over the feet: the centre of mass off them (or the
        // spine past its range, whichever the pose gets to first).
        const khy::Pose& lean = rest;
        const int spine = bone("spine_01");
        const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), khy::modelForward(ual())));
        const glm::mat3 parent(khy::poseToModel(ual(), rest)[size_t(ual().bones[size_t(spine)].parent)]);
        for (float sign : { 1.0f, -1.0f }) {
            khy::Pose q = lean;
            q[size_t(spine)].r = glm::normalize(glm::angleAxis(glm::radians(80.0f * sign), glm::normalize(glm::inverse(parent) * side)) * q[size_t(spine)].r);
            const glm::vec3 head(khy::poseToModel(ual(), q)[size_t(bone("head"))][3]);
            if (glm::dot(head, khy::modelForward(ual())) <= 0.0f) continue; // leaning back: try the other way
            khy::MotionVerifier w(ual(), &ual());
            w.feed(standing(q));
            const auto r = w.report();
            std::printf("[ verify ] bent far forward: %s\n", r.text().c_str());
            EXPECT_TRUE(has(r, K::Balance) || has(r, K::Joint, "spine")) << r.text();
        }
    }
}

// The engine's own scenarios (the starter player's layers): every frame within the body's limits,
// the balance rules kept, a foot always down at a walk. Twitches are reported (the clips' own
// pops count too), not failed here: test_kerb_gait holds them to the flat walk's.
// G119 round 5 (destruction_demo 9f0c6592f: legs crossed on screen, 0 crossed flags): one shin through the other, and
// the feet past each other, are crossed legs whichever way the hips face; a leg a little in is not.
TEST(MotionVerifier, AShinThroughTheOtherLegIsCrossedLegs) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    using K = khy::MotionVerifier::Kind;
    const khy::Pose rest = restPose();
    const int thigh = bone("thigh_r"), thighL = bone("thigh_l"), footR = bone("foot_r");
    ASSERT_GE(thigh, 0);
    ASSERT_GE(thighL, 0);
    ASSERT_GE(footR, 0);
    const std::vector<glm::mat4> m = khy::poseToModel(ual(), rest);
    glm::vec3 left = glm::vec3(m[size_t(thighL)][3]) - glm::vec3(m[size_t(thigh)][3]);
    left.y = 0.0f;
    left = glm::normalize(left);
    const glm::vec3 fwd = khy::modelForward(ual());
    const glm::mat3 parent(m[size_t(ual().bones[size_t(thigh)].parent)]);
    const glm::vec3 axisLocal = glm::normalize(glm::inverse(parent) * fwd);
    // The right thigh turned about the body's forward axis, towards the left leg.
    auto inBy = [&](float deg) {
        for (float sign : { 1.0f, -1.0f }) {
            khy::Pose q = rest;
            q[size_t(thigh)].r = glm::normalize(glm::angleAxis(glm::radians(deg * sign), axisLocal) * q[size_t(thigh)].r);
            const glm::vec3 a(khy::poseToModel(ual(), q)[size_t(footR)][3]), a0(m[size_t(footR)][3]);
            if (glm::dot(a - a0, left) > 0.0f) return q;
        }
        return khy::Pose(rest);
    };
    {
        khy::MotionVerifier v(ual(), &ual());
        v.feed(standing(rest));
        EXPECT_FALSE(has(v.report(), K::Crossed)) << v.report().text();
    }
    {
        khy::MotionVerifier v(ual(), &ual());
        v.feed(standing(inBy(4.0f)));
        std::printf("[ verify ] leg 4 degrees in: %s\n", v.report().text().c_str());
        EXPECT_FALSE(has(v.report(), K::Crossed, "through")) << v.report().text();
        EXPECT_FALSE(has(v.report(), K::Crossed, "feet past")) << v.report().text();
    }
    {
        khy::MotionVerifier v(ual(), &ual());
        v.feed(standing(inBy(20.0f)));
        std::printf("[ verify ] leg 20 degrees in: %s\n", v.report().text().c_str());
        EXPECT_TRUE(has(v.report(), K::Crossed, "left calf through right calf") || has(v.report(), K::Crossed, "right calf through left thigh"))
            << v.report().text();
        EXPECT_TRUE(has(v.report(), K::Crossed, "feet past each other")) << v.report().text();
    }
}

TEST(MotionVerifier, TheKerbTheRunStartAndTheCarryAreClean) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    using K = khy::MotionVerifier::Kind;
    struct Case {
        const char* name;
        khy::LocomotionScenario s;
        bool strict = true; // false: reported only, an open bug (engine/src/animation/procedural/README.md "Open")
    };
    std::vector<Case> cases;
    auto add = [&](const char* name, float h, float speed, float still, float kgL, float kgR, int stairs = 0) {
        khy::LocomotionScenario s;
        s.name = name;
        s.stepHeight = h;
        s.speed = speed;
        s.standStill = still;
        s.heldKg[0] = kgL;
        s.heldKg[1] = kgR;
        s.stairs = stairs;
        cases.push_back({ name, s, true });
    };
    add("flat walk", 0.0f, 1.6f, 0.0f, -1, -1);
    add("kerb +5 cm walk", 0.05f, 1.6f, 0.0f, -1, -1);
    add("kerb -5 cm walk", -0.05f, 1.6f, 0.0f, -1, -1);
    add("kerb +5 cm jog", 0.05f, 3.6f, 0.0f, -1, -1);
    add("kerb -5 cm jog", -0.05f, 3.6f, 0.0f, -1, -1);
    add("run start at a +5 cm kerb", 0.05f, 3.6f, 1.0f, -1, -1);
    add("run start at a -5 cm kerb", -0.05f, 3.6f, 1.0f, -1, -1);
    add("carry 10 kg right, walk", 0.0f, 1.6f, 0.0f, -1, 10);
    add("carry 20 kg both, walk", 0.0f, 1.6f, 0.0f, 10, 10);
    add("stairs up, walk", 0.17f, 1.2f, 0.0f, -1, -1, 8);
    add("stairs down, walk", -0.17f, 1.2f, 0.0f, -1, -1, 8);
    add("stairs up, jog", 0.17f, 3.0f, 0.0f, -1, -1, 8);
    add("stairs down, jog", -0.17f, 3.0f, 0.0f, -1, -1, 8);
    // Open (2026-11-24): jogging down 8 stairs at 3 m/s the feet fall behind (a tread a step can't
    // keep up), knees bend backwards; up, the swing foot flies 7 m/s past the clip. Reported until fixed.
    cases[cases.size() - 2].strict = false;
    cases[cases.size() - 1].strict = false;
    for (const Case& c : cases) {
        khy::MotionVerifier::Report r;
        ASSERT_TRUE(khy::runLocomotionScenario(ual(), c.s, r));
        std::printf("[ verify ] %-28s %s%s\n", c.name, c.strict ? "" : "(open, not failed) ", r.text().c_str());
        if (!c.strict) continue;
        EXPECT_EQ(r.count(K::Balance), 0u) << c.name;
        EXPECT_EQ(r.count(K::Airborne), 0u) << c.name;
        EXPECT_EQ(r.count(K::Overlap), 0u) << c.name;
        EXPECT_EQ(r.count(K::Joint), 0u) << c.name;
    }
}

// Kees on the web demo (2026-11-29): the hands clip. On flat ground at a walk, a jog and a sprint (the starter's clips and
// speeds) the clip's own swinging arms stay out of the trunk (the verifier's arm-in-trunk overlaps, BodyShape capsules);
// the clipping he saw is elsewhere (a guard, not the fix).
TEST(MotionVerifier, TheSwingingArmsStayOutOfTheTrunkAtEveryPace) {
    using K = khy::MotionVerifier::Kind;
    for (float speed : { 1.6f, 3.6f, 6.2f }) {
        khy::LocomotionScenario s;
        s.name = "flat";
        s.speed = speed;
        khy::MotionVerifier::Report r;
        ASSERT_TRUE(khy::runLocomotionScenario(ual(), s, r));
        EXPECT_EQ(r.count(K::Overlap), 0u) << speed << " m/s: " << r.text();
    }
}

// Task 46 (2026-11-26): the toes. A foot rolling over its toes on the ground keeps the toe tip on it, not in it: the
// ball bone bends the toe up (CharacterIk::bendToes). The verifier measures the toe tip's depth under the ground;
// the same walks with the bend off (toeBendMax 0) are the "before" numbers. [proven, headless verifier]
TEST(MotionVerifier, TheToesBendSoTheTipsStayOutOfTheGround) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    struct Case {
        const char* name;
        float h, speed, still;
        int stairs;
        bool crouch;
        bool clean; // the tips must stay out entirely
    };
    const Case cases[] = {
        { "flat walk", 0.0f, 1.6f, 0.0f, 0, false, true },
        { "flat jog", 0.0f, 3.6f, 0.0f, 0, false, false },
        { "crouch walk", 0.0f, 1.0f, 0.0f, 0, true, true },
        { "kerb +5 cm walk", 0.05f, 1.6f, 0.0f, 0, false, true },
        { "stairs down, walk", -0.17f, 1.2f, 0.0f, 8, false, false },
        { "stairs up, walk", 0.17f, 1.2f, 0.0f, 8, false, false },
    };
    for (const Case& c : cases) {
        khy::LocomotionScenario s;
        s.name = c.name;
        s.stepHeight = c.h;
        s.speed = c.speed;
        s.standStill = c.still;
        s.stairs = c.stairs;
        s.crouch = c.crouch;
        uint64_t frames[2] = { 0, 0 };
        for (int on = 0; on < 2; ++on) {
            khy::CharacterIk probe(ual(), &ual());
            khy::CharacterIk::Settings st = probe.settings();
            int pelvis = -1;
            for (size_t b = 0; b < ual().bones.size(); ++b)
                if (khy::canonicalBoneName(ual().bones[b].name) == "pelvis") pelvis = static_cast<int>(b);
            st.tall.on = true;
            st.feet.soleSnap = 0.03f;
            if (pelvis >= 0) st.tall.height = khy::computeRestPose(ual())[static_cast<size_t>(pelvis)][3].y;
            if (!on) st.toeBendMax = 0.0f;
            khy::MotionVerifier::Report r;
            if (!khy::runLocomotionScenario(ual(), s, r, &st)) GTEST_SKIP() << "the crouch clips are missing";
            for (const khy::MotionVerifier::Violation& v : r.violations)
                if (v.kind == khy::MotionVerifier::Kind::ToeTip) frames[on] += v.frames;
            std::printf("[ toes ] %-18s bend %s: toe tip in the ground on %llu frames\n", c.name, on ? "on " : "off", static_cast<unsigned long long>(frames[on]));
        }
        EXPECT_LE(frames[1], frames[0]) << c.name << ": the bend never makes it worse";
        // (P2, the smoother walk: the crouch walk's foot comes down 1.5 cm slower, 3 frames of a tip within 1 mm of the ground.)
        if (c.clean) { EXPECT_LE(frames[1], 3u) << c.name; }
    }
}

// Task 46b: hands and feet on their contacts. A hand given a target 3 cm from its wrist and one 9 cm from it: the report counts the
// frames, gives the mean and the worst distance, and only the 9 cm one is a Reach violation (past the 4 cm tolerance).
TEST(MotionVerifier, HandsOnTheirContactsAreMeasuredInCentimetres) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    using K = khy::MotionVerifier::Kind;
    const khy::Pose rest = restPose();
    const int hand = bone("hand_l");
    ASSERT_GE(hand, 0);
    const glm::vec3 wrist(khy::poseToModel(ual(), rest)[size_t(hand)][3]);
    khy::MotionVerifier v(ual(), &ual());
    khy::MotionVerifier::Frame f = standing(rest);
    khy::MotionVerifier::Target t;
    t.side = 0;
    t.tolerance = 0.04f;
    t.what = "ledge top";
    t.point = wrist + glm::vec3(0.0f, 0.03f, 0.0f);
    f.handTargets = { t };
    v.feed(f);
    EXPECT_FALSE(has(v.report(), K::Reach)) << v.report().text();
    t.point = wrist + glm::vec3(0.0f, 0.09f, 0.0f);
    f.handTargets = { t };
    v.feed(f);
    const auto r = v.report();
    EXPECT_EQ(r.contactFrames[0], 2u);
    EXPECT_EQ(r.contactFrames[1], 0u);
    EXPECT_NEAR(r.contactMean[0], 0.06f, 0.002f);
    EXPECT_NEAR(r.contactWorst[0], 0.09f, 0.002f);
    EXPECT_TRUE(has(r, K::Reach, "hand_l to ledge top")) << r.text();
    EXPECT_NE(r.text().find("hands on their contacts: 2 frames, mean 6.0 cm, worst 9.0 cm"), std::string::npos) << r.text();
}

// Walk start (2026-11-25): the body gets its pace at once (a key press: no ramp), from standing and as spawned.
TEST(MotionVerifier, WalkStartKeepsAFootDown) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    using K = khy::MotionVerifier::Kind;
    for (float still : { 0.0f, 0.5f, 0.83f, 1.1f })
        for (float speed : { 1.2f, 1.6f, 3.6f })
            for (float accel : { 16.0f, 1000.0f }) {
                khy::LocomotionScenario s;
                s.name = "walk start";
                s.standStill = still;
                s.speed = speed;
                s.accel = accel;
                s.seconds = 2.0f;
                khy::MotionVerifier::Report r;
                ASSERT_TRUE(khy::runLocomotionScenario(ual(), s, r));
                std::printf("[ verify ] walk start still %.2f speed %.1f accel %.0f: air %llu hard %s\n", double(still), double(speed), double(accel), static_cast<unsigned long long>(r.count(K::Airborne)), r.text().substr(0, 120).c_str());
                EXPECT_EQ(r.count(K::Airborne), 0u) << still << " " << speed << " " << accel;
            }
}

// A stop that steps back (Chaos Buddies, 2026-11-25): the body runs at 3.5 m/s, slows to 0.3, then goes BACK at 1 m/s. The hips follow the
// root exactly (nothing is held back); the verifier's smoothed pace still points forward right after the turn and said "hips held back 17x".
TEST(MotionVerifier, ABodyThatTurnsRoundIsNotHeldBack) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    const khy::Pose rest = restPose();
    khy::MotionVerifier v(ual(), &ual());
    float x = 0.0f;
    for (int f = 0; f < 240; ++f) {
        const float t = float(f) / 60.0f;
        const float vel = t < 1.0f ? 3.5f : t < 1.3f ? 3.5f - (3.5f - 0.3f) * ((t - 1.0f) / 0.3f) : t < 1.5f ? 0.3f - 1.6f * ((t - 1.3f) / 0.2f) : -1.3f;
        x += vel / 60.0f;
        khy::MotionVerifier::Frame fr = standing(rest);
        fr.dt = 1.0f / 60.0f;
        fr.toWorld = glm::translate(glm::mat4(1.0f), glm::vec3(x, 0.0f, 0.0f));
        fr.velocity = glm::vec3(vel, 0.0f, 0.0f);
        v.feed(fr);
    }
    const auto r = v.report();
    EXPECT_FALSE(has(r, khy::MotionVerifier::Kind::Fluidity, "hips held back")) << r.text();
}

// The stair cadence test switch (KHY_STAIR_CADENCE=2.6|2.0|1.7|clip): "clip" is the clip's own step rate,
// read from its foot landings; a walk's is about two steps a second.
TEST(MotionVerifier, TheClipsStepRateIsReadFromItsLandings) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    khy::LocomotionScenario s;
    s.name = "flat walk";
    s.speed = 1.6f;
    khy::MotionVerifier::Report r;
    ASSERT_TRUE(khy::runLocomotionScenario(ual(), s, r));
    std::printf("[ verify ] clip step rate at 1.6 m/s: %.2f steps/s\n", double(r.clipStepRate));
    EXPECT_GT(r.clipStepRate, 1.2f);
    EXPECT_LT(r.clipStepRate, 3.2f);
}

// Task 218-36: the stairs suite, 5 ok + 3 hard + 2 impossible. OK ones must have no hard break (a joint past its limit,
// an overlap, balance lost, both feet up, footing); hard and impossible ones are reported (with their twitch frames and
// the film recipe) until the layer does them: an open scenario is a task, not a failure of this test.
// KHY_SUITE_REPORT=<file> writes the table as markdown for the PC thread.
TEST(MotionSuite, StairsFiveOkThreeHardTwoImpossible) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    using K = khy::MotionVerifier::Kind;
    const std::vector<khy::SuiteScenario> suite = khy::scenarioSuite("stairs");
    ASSERT_EQ(suite.size(), 10u);
    int ok = 0, hard = 0, impossible = 0;
    for (const auto& s : suite) (s.tier == khy::SuiteScenario::Tier::Ok ? ok : s.tier == khy::SuiteScenario::Tier::Hard ? hard : impossible)++;
    EXPECT_EQ(ok, 5);
    EXPECT_EQ(hard, 3);
    EXPECT_EQ(impossible, 2);
    std::string md = "| scenario | tier | verifier | hard-break frames | twitch frames | speed kept | step evenness |\n|---|---|---|---|---|---|---|\n";
    for (const auto& s : suite) {
        khy::MotionVerifier::Report r;
        ASSERT_TRUE(khy::runLocomotionScenario(ual(), s.scenario, r));
        const uint64_t twitch = r.count(K::Twitch), hardFrames = r.framesBad > 0 ? [&] { uint64_t h = 0; for (const auto& v : r.violations) if (v.kind != K::Twitch && v.kind != K::Floating && v.kind != K::ToeTip) h += v.frames; return h; }() : 0;
        std::printf("[ suite ] toe tip frames %-28s %llu\n", s.scenario.name.c_str(), static_cast<unsigned long long>(r.count(K::ToeTip)));
        std::printf("[ suite ] %-28s %-10s %s hard %llu twitch %llu kept %.0f%% even %.0f%% of-asked %.0f%%\n", s.scenario.name.c_str(), khy::tierName(s.tier), r.pass() ? "PASS" : "FAIL", static_cast<unsigned long long>(hardFrames),
                    static_cast<unsigned long long>(twitch), r.speedKept * 100.0, double(r.stepEvenness) * 100.0, r.speedOfAsked * 100.0);
        char row[400];
        std::snprintf(row, sizeof(row), "| %s | %s | %s | %llu | %llu | %.0f%% | %.0f%% |\n", s.scenario.name.c_str(), khy::tierName(s.tier), r.pass() ? "PASS" : "FAIL", static_cast<unsigned long long>(hardFrames),
                      static_cast<unsigned long long>(twitch), r.speedKept * 100.0, double(r.stepEvenness) * 100.0);
        md += row;
        md += "";
        // No speed lost on stairs (Kees's rule), measured against the pace asked for, not a controller's cap: a jog down is
        // carried by the clip's legs (StairGait jog latch), so nothing caps it. Up a flight the gait always steps (2026-11-29: the
        // clip's legs ran through the risers, the web demo), and a jog up at 3 m/s is held to the legs' pace for a moment as the
        // flight starts. Kees 2026-12-01 picked clean feet over full speed for the run up (2-3 treads a step, never 6-7 in one
        // stride): the jog up now steps every two treads to the top and keeps 92% of the pace (96.5% when it leapt the flight).
        if (s.tier != khy::SuiteScenario::Tier::Impossible) {
            const bool jogUp = s.scenario.stepHeight > 0.0f && s.scenario.speed > 2.5f;
            EXPECT_GE(r.speedOfAsked, jogUp ? 0.90 : 0.97) << s.scenario.name << ": the pace asked for was not kept";
        }
        if (s.tier == khy::SuiteScenario::Tier::Ok) {
            // Down at a walk past what the gait follows (stairs-4) the clip's legs carry the flight: a foot half over an edge
            // (footing) is still open there (12 frames with the lock's edge fix, 54 before); anything else hard is a failure.
            uint64_t footing = 0;
            for (const auto& v : r.violations) if (v.kind == K::Footing) footing += v.frames;
            EXPECT_EQ(hardFrames - footing, 0u) << s.scenario.name << ": " << r.text();
            EXPECT_LE(footing, 20u) << s.scenario.name;
            // Task 46b: the toe tip out of the riser. The foot is planted by the rig's own toe length (CharacterIk reads the leaf bone) with the
            // heel over the back edge on a tread too short for it; 107 and 125 frames before, 0 to 12 now.
            EXPECT_LE(r.count(K::ToeTip), 12u) << s.scenario.name << ": a toe tip in a riser";
        }
    }
    md += "\nFilm recipes:\n";
    for (const auto& s : suite) md += "- **" + s.scenario.name + "** (" + khy::tierName(s.tier) + "): " + s.what + " " + s.film + "\n";
    if (const char* path = std::getenv("KHY_SUITE_REPORT")) {
        if (std::FILE* f = std::fopen(path, "w")) {
            std::fputs(md.c_str(), f);
            std::fclose(f);
        }
    }
}

// Chaos Buddies' log (2026-11-25): a run (3.5 m/s) that stops (0.33) and goes straight into a slow walk (0.5-1.0 m/s) dropped both
// foot locks and had both feet up for 5 frames, the hips jumping 17 x the pace. Plain runs pass; only stop-then-start tripped it.
TEST(MotionSuite, ARunThatStopsAndSetsOffAgainNeverHasBothFeetUp) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    struct Case { const char* name; float stopFor, stopSpeed, walk; };
    for (const Case& c : {Case{"run-stop-walk-0.5", 0.4f, 0.33f, 0.5f}, Case{"run-stop-walk-1.0", 0.4f, 0.33f, 1.0f}, Case{"run-stop-walk-0.7-long", 1.0f, 0.2f, 0.7f},
                          Case{"run-stop-walk-0.8-short", 0.15f, 0.33f, 0.8f}}) {
        khy::LocomotionScenario sc;
        sc.name = c.name;
        sc.speed = 3.5f;
        sc.seconds = 6.0f;
        sc.speedPlan = {{0.0f, 3.5f}, {2.0f, c.stopSpeed}, {2.0f + c.stopFor, c.walk}};
        khy::MotionVerifier::Report r;
        ASSERT_TRUE(khy::runLocomotionScenario(ual(), sc, r));
        const uint64_t air = r.count(khy::MotionVerifier::Kind::Airborne);
        if (std::getenv("KHY_WD_REPORT")) std::printf("[ runstop ] %s airborne %llu hard-text: %s\n", c.name, static_cast<unsigned long long>(air), r.text().c_str());
        EXPECT_EQ(air, 0u) << c.name << ": " << r.text();
        uint64_t hard = 0;
        for (const auto& v : r.violations) if (v.kind != khy::MotionVerifier::Kind::Twitch && v.kind != khy::MotionVerifier::Kind::Floating && v.kind != khy::MotionVerifier::Kind::ToeTip
            && !(v.kind == khy::MotionVerifier::Kind::Balance && v.worst < 0.001f)) hard += v.frames; // (P2: 0.1-0.8 mm past the 0.2 m limit is the margin the smoother walk gave up)
        EXPECT_EQ(hard, 0u) << c.name << ": " << r.text(); // (toes into the floor at the stop, the lean after it)
    }
}

// The walk demo's stairs (riser 20 cm, tread 40 cm) and four other flights, going down at 0.7 to 3 m/s, none of it held back.
// The walk16 PC film (2026-11-25) showed the trailing foot flicking to hip height behind the body at 1.36 m/s: the gait's quick
// one-tread steps left the feet 0.5 m behind (221 to 306 hard-break frames on this flight). Above what a tread a step follows
// (StairGait maxCadenceDown x tread) the clip's legs carry the flight (a jog).
TEST(MotionSuite, TheWalkDemoStairsDownKeepEachFootNearItsTread) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    const float shapes[][2] = {{0.17f, 0.30f}, {0.20f, 0.40f}, {0.18f, 0.35f}, {0.15f, 0.28f}, {0.22f, 0.25f}};
    for (float speed : {0.7f, 1.0f, 1.36f, 1.6f, 2.4f, 3.0f}) {
        for (const auto& sh : shapes) {
            khy::LocomotionScenario sc;
            char name[64];
            std::snprintf(name, sizeof(name), "down-r%.0f-t%.0f-%.2fms", double(sh[0] * 100), double(sh[1] * 100), double(speed));
            sc.name = name;
            sc.stepHeight = -sh[0];
            sc.tread = sh[1];
            sc.stairs = 8;
            sc.speed = speed;
            sc.seconds = 5.0f;
            khy::MotionVerifier::Report r;
            ASSERT_TRUE(khy::runLocomotionScenario(ual(), sc, r));
            uint64_t hard = 0;
            for (const auto& v : r.violations) if (v.kind != khy::MotionVerifier::Kind::Twitch && v.kind != khy::MotionVerifier::Kind::Floating && v.kind != khy::MotionVerifier::Kind::ToeTip) hard += v.frames;
            if (std::getenv("KHY_WD_REPORT")) std::printf("[ walkdemo ] %s hard %llu twitch %llu even %.0f%% kept %.0f%%\n", name, static_cast<unsigned long long>(hard), static_cast<unsigned long long>(r.count(khy::MotionVerifier::Kind::Twitch)), double(r.stepEvenness) * 100.0, r.speedKept * 100.0);
            if (std::getenv("KHY_WD_KINDS")) {
                std::printf("[ walkdemo kinds ] %s:", name);
                for (const auto& v : r.violations) if (v.kind != khy::MotionVerifier::Kind::Twitch && v.kind != khy::MotionVerifier::Kind::Floating && v.kind != khy::MotionVerifier::Kind::ToeTip) std::printf(" %s %s %llu (f%llu worst %.3f%s, limit %.3f);", khy::MotionVerifier::kindName(v.kind), v.part.c_str(), static_cast<unsigned long long>(v.frames), static_cast<unsigned long long>(v.firstFrame), double(v.worst), v.unit.c_str(), double(v.limit));
                std::printf("\n");
            }
            // A standing foot held over the ground (FootLock::holdMaxAir: before it a foot was held up to 0.2-0.6 m over the tread below for up to 128 frames; now <= 7): a ratchet.
            EXPECT_LE(r.count(khy::MotionVerifier::Kind::Floating), 12u) << name << ": a held foot hangs over the ground";
            if (std::getenv("KHY_WD_REPORT")) std::printf("[ walkdemo ] %s floating %llu\n", name, static_cast<unsigned long long>(r.count(khy::MotionVerifier::Kind::Floating)));
            EXPECT_LE(hard, 100u) << name; // (the edge fix: was 140; worst measured 88)
            EXPECT_GE(r.stepEvenness, 0.9) << name;
            EXPECT_GE(r.speedKept, 0.97) << name << ": no speed lost on stairs";
        }
    }
}

// R11 (Kees 2026-11-26: "nothing passes through walls, everything reacts"): a forearm through a wall fails; the same body
// standing on the floor next to the wall, a hand on it, is clean (the lines are cut 3 cm short at both ends).
TEST(MotionVerifier, ALimbThroughAWallFailsAndOneOnItDoesNot) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    using K = khy::MotionVerifier::Kind;
    const khy::Pose rest = restPose();
    const std::vector<glm::mat4> model = khy::poseToModel(ual(), rest);
    const glm::vec3 elbow(model[size_t(bone("lowerarm_r"))][3]), wrist(model[size_t(bone("hand_r"))][3]);
    const glm::vec3 along = glm::normalize(wrist - elbow);
    // A wall 6 cm thick, square to the forearm: through its middle, or with its face 1 cm past the wrist.
    auto wall = [&](glm::vec3 centre) {
        return [centre, along](const glm::vec3& a, const glm::vec3& b, float& fraction) {
            const float da = glm::dot(a - centre, along), db = glm::dot(b - centre, along), h = 0.03f;
            if (std::abs(da) <= h) { fraction = 0.0f; return true; } // starts inside
            const float face = da < 0.0f ? -h : h;
            if ((da - face) * (db - face) > 0.0f) return false;       // never reaches the near face
            fraction = (da - face) / (da - db);
            return true;
        };
    };
    // And the floor under the feet: everything below y = 0.
    auto floorAnd = [](auto other) {
        return [other](const glm::vec3& a, const glm::vec3& b, float& fraction) {
            float best = 2.0f, f = 1.0f;
            if (other(a, b, f)) best = f;
            if (a.y <= 0.0f) best = 0.0f;
            else if (b.y < 0.0f) best = std::min(best, a.y / (a.y - b.y));
            fraction = std::min(best, 1.0f);
            return best <= 1.0f;
        };
    };
    {
        khy::MotionVerifier v(ual(), &ual());
        khy::MotionVerifier::Frame f = standing(rest);
        f.solid = floorAnd(wall(0.5f * (elbow + wrist)));
        v.feed(f);
        const auto r = v.report();
        std::printf("[ verify ] forearm through a wall: %s\n", r.text().c_str());
        EXPECT_TRUE(has(r, K::Through, "lowerarm_r in a wall")) << r.text();
        EXPECT_FALSE(has(r, K::Through, "calf")) << "standing on the floor is not in it";
    }
    {
        khy::MotionVerifier v(ual(), &ual());
        khy::MotionVerifier::Frame f = standing(rest);
        f.solid = floorAnd(wall(wrist + along * 0.04f)); // the hand against the wall
        v.feed(f);
        EXPECT_FALSE(has(v.report(), K::Through)) << v.report().text();
    }
}
