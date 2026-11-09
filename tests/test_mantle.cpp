// ALS-style mantling (kke/Mantle.h): curves, the low/high mapping, the
// body's path through a mantle, JSON for the editor, baking from a clip.
#include "kke/Animator.h"
#include "kke/Mantle.h"
#include "kke/ModelAsset.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>

namespace {

using kke::MantleAsset;
using kke::MantleCurve;
using kke::MantleKey;
using kke::MantleMotion;
using kke::MantleSet;
using kke::MantleType;

std::shared_ptr<const MantleSet> defaults() { return std::make_shared<const MantleSet>(MantleSet::defaults()); }

} // namespace

TEST(Mantle, CurveSamplesLinearlyAndClamps) {
    MantleCurve c;
    c.keys = { MantleKey{ 0.0f, 0.0f, 0.0f, 1.0f, -1.0f }, MantleKey{ 1.0f, 1.0f, 1.0f, 1.0f, 0.5f } };
    EXPECT_NEAR(c.sample(0.5f).position, 0.5f, 1e-5f);
    EXPECT_NEAR(c.sample(0.5f).xyCorrection, 0.5f, 1e-5f);
    // No height on the first key: it is the position (0); halfway to 0.5.
    EXPECT_NEAR(c.sample(0.5f).height, 0.25f, 1e-5f);
    EXPECT_NEAR(c.sample(-3.0f).position, 0.0f, 1e-5f);
    EXPECT_NEAR(c.sample(9.0f).position, 1.0f, 1e-5f);
    EXPECT_FLOAT_EQ(c.length(), 1.0f);
}

TEST(Mantle, HeightMapsPlayRateAndStartPosition) {
    MantleAsset a;
    a.curve.keys = { MantleKey{ 0.0f, 0.0f, 1.0f, 1.0f, 0.0f }, MantleKey{ 2.0f, 1.0f, 1.0f, 1.0f, 1.0f } };
    a.lowHeight = 1.0f;
    a.highHeight = 2.0f;
    a.lowPlayRate = 1.2f;
    a.highPlayRate = 1.0f;
    a.lowStartPosition = 0.6f;
    a.highStartPosition = 0.0f;
    EXPECT_NEAR(a.playRate(1.5f), 1.1f, 1e-5f);
    EXPECT_NEAR(a.startPosition(1.5f), 0.3f, 1e-5f);
    EXPECT_NEAR(a.playRate(0.2f), 1.2f, 1e-5f); // clamped below
    EXPECT_NEAR(a.startPosition(5.0f), 0.0f, 1e-5f);
}

TEST(Mantle, FittedStartsBeginAtTheRealHeight) {
    const MantleSet set = MantleSet::defaults();
    for (MantleType t : { MantleType::Low, MantleType::High }) {
        const MantleAsset& a = set.get(t);
        for (float top : { a.lowHeight, a.highHeight }) {
            const float h = a.curve.sample(a.startPosition(top)).height;
            // Where the curve starts, the body is `top` below the target.
            EXPECT_NEAR(a.down * (1.0f - h), top, 0.05f) << kke::mantleTypeName(t) << " top " << top;
        }
    }
}

TEST(Mantle, ChoosesLowHighAndFallingCatch) {
    const MantleSet set = MantleSet::defaults();
    EXPECT_EQ(kke::chooseMantle(set, 0.9f, false), MantleType::Low);
    EXPECT_EQ(kke::chooseMantle(set, 1.8f, false), MantleType::High);
    EXPECT_EQ(kke::chooseMantle(set, 0.9f, true), MantleType::FallingCatch);
    // From a hang it is always the hang climb, whatever the height.
    EXPECT_EQ(kke::chooseMantle(set, 0.9f, false, true), MantleType::FromHang);
    EXPECT_EQ(kke::chooseMantle(set, 2.05f, true, true), MantleType::FromHang);
    EXPECT_STREQ(kke::mantleTypeName(MantleType::FromHang), "fromHang");
}

TEST(Mantle, MotionStartsWhereTheBodyIsAndEndsOnTheTarget) {
    const auto set = defaults();
    for (float top : { 0.6f, 1.0f, 1.4f, 1.9f }) {
        const MantleType type = kke::chooseMantle(*set, top, false);
        const glm::vec3 start(0.0f, 0.0f, 0.0f), target(0.0f, top, -0.9f);
        MantleMotion m;
        m.start(set, type, top, start, 20.0f, target, 0.0f); // facing a little off the wall
        MantleMotion::Pose p = m.pose(target, 0.0f);
        EXPECT_NEAR(glm::length(p.feet - start), 0.0f, 1e-4f);
        EXPECT_NEAR(p.yaw, 20.0f, 1e-3f);
        float lowest = 1e9f;
        int frames = 0;
        while (!m.finished() && frames < 600) {
            p = m.update(1.0f / 60.0f, target, 0.0f);
            lowest = std::min(lowest, p.feet.y);
            ++frames;
        }
        ASSERT_TRUE(m.finished()) << top;
        EXPECT_NEAR(glm::length(p.feet - target), 0.0f, 1e-3f) << top;
        EXPECT_NEAR(p.yaw, 0.0f, 1e-3f);
        // Never sinks noticeably below where it started (the blend in hides
        // a clip made for a higher top).
        EXPECT_GT(lowest, -0.12f) << top;
        EXPECT_NEAR(m.duration(), static_cast<float>(frames) / 60.0f, 2.0f / 60.0f);
    }
}

TEST(Mantle, MovingTargetCarriesTheBody) {
    const auto set = defaults();
    MantleMotion m;
    m.start(set, MantleType::Low, 1.0f, glm::vec3(0.0f), 0.0f, glm::vec3(0, 1, -0.8f), 0.0f);
    glm::vec3 target(0, 1, -0.8f);
    MantleMotion::Pose p;
    while (!m.finished()) {
        target.x += 1.0f / 60.0f; // the ledge moves sideways at 1 m/s
        p = m.update(1.0f / 60.0f, target, 0.0f);
    }
    EXPECT_NEAR(glm::length(p.feet - target), 0.0f, 1e-3f);
}

TEST(Mantle, JsonRoundTripsAndRejectsTypos) {
    MantleSet a = MantleSet::defaults();
    a.high.clip = "MyClimb";
    a.high.back = 0.42f;
    a.highFrom = 1.4f;
    MantleSet b;
    std::string err;
    ASSERT_TRUE(b.fromJson(a.toJson(), &err)) << err;
    EXPECT_EQ(b.high.clip, "MyClimb");
    EXPECT_NEAR(b.high.back, 0.42f, 1e-5f);
    EXPECT_NEAR(b.highFrom, 1.4f, 1e-5f);
    ASSERT_EQ(b.low.curve.keys.size(), a.low.curve.keys.size());
    EXPECT_NEAR(b.low.curve.keys[2].height, a.low.curve.keys[2].height, 1e-5f);

    // A partial file changes only what it names.
    MantleSet c = MantleSet::defaults();
    ASSERT_TRUE(c.fromJson(R"({"low": {"clip": "Hop"}})", &err)) << err;
    EXPECT_EQ(c.low.clip, "Hop");
    EXPECT_EQ(c.high.clip, MantleSet::defaults().high.clip);

    MantleSet d = MantleSet::defaults();
    EXPECT_FALSE(d.fromJson(R"({"low": {"clipp": "Hop"}})", &err));
    EXPECT_NE(err.find("clipp"), std::string::npos);
    EXPECT_EQ(d.low.clip, MantleSet::defaults().low.clip); // unchanged on error
    EXPECT_FALSE(d.fromJson(R"({"low": {"keys": [[0, 0, 0]]}})", &err));
    EXPECT_FALSE(d.fromJson(R"({"low": {"keys": [[1, 0, 0, 0], [0, 1, 1, 1]]}})", &err));
    EXPECT_FALSE(d.fromJson("not json", &err));
}

namespace {

// root -> pelvis (1 m up) -> thighs; the clip lifts the pelvis 1 m and
// moves it 0.5 m forward (+Z), up first, then in, then snaps back.
kke::ModelData climbingModel() {
    kke::ModelData m;
    auto bone = [&](const char* name, int parent, glm::vec3 at) {
        kke::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        m.bones.push_back(b);
    };
    bone("root", -1, glm::vec3(0.0f));
    bone("pelvis", 0, glm::vec3(0, 1, 0));
    bone("thigh_l", 1, glm::vec3(0.1f, 0, 0));
    bone("thigh_r", 1, glm::vec3(-0.1f, 0, 0));
    kke::ModelAnimation a;
    a.name = "Climb_Test";
    a.sampleRate = 30.0f;
    const int frames = 31;
    a.duration = 1.0f;
    for (int f = 0; f < frames; ++f) {
        const float t = static_cast<float>(f) / (frames - 1);
        const float up = std::min(1.0f, t / 0.6f), in = std::clamp((t - 0.4f) / 0.5f, 0.0f, 1.0f);
        std::vector<glm::mat4> pose(4);
        pose[0] = glm::mat4(1.0f);
        pose[1] = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f + up, 0.5f * in));
        if (f == frames - 1) pose[1] = m.bones[1].localRest; // the snap back of a clip authored in place
        pose[2] = m.bones[2].localRest;
        pose[3] = m.bones[3].localRest;
        a.frames.push_back(pose);
    }
    m.animations.push_back(a);
    return m;
}

} // namespace

TEST(Mantle, BakesTheCurveFromTheClipAndMakesItInPlace) {
    const kke::ModelData model = climbingModel();
    kke::AnimationSet set(model);
    const kke::MantleBake bake = kke::bakeMantle(set, model, 0, 1, true);
    ASSERT_TRUE(bake.ok) << bake.why;
    EXPECT_NEAR(bake.rise, 1.0f, 0.02f);
    EXPECT_NEAR(bake.forward, 0.5f, 0.02f);
    EXPECT_NEAR(bake.asset.down, 1.0f, 0.02f);
    EXPECT_NEAR(bake.asset.back, 0.5f, 0.02f);
    EXPECT_EQ(bake.asset.clip, "Climb_Test");
    // Height leads: halfway through, the body is mostly up but not yet in.
    const kke::MantleKey mid = bake.asset.curve.sample(0.5f);
    EXPECT_GT(mid.height, 0.75f);
    EXPECT_LT(mid.position, 0.3f);
    EXPECT_NEAR(bake.asset.curve.sample(1.0f).position, 1.0f, 1e-4f);
    // In place now: the pelvis stays where frame 0 has it.
    const std::vector<glm::vec3> track = set.boneTrack(model, 1, 0, 11);
    for (const glm::vec3& p : track) EXPECT_NEAR(glm::length(p - glm::vec3(0, 1, 0)), 0.0f, 1e-4f);
}

TEST(Mantle, BakeRefusesAClipThatDoesNotClimb) {
    kke::ModelData model = climbingModel();
    for (auto& f : model.animations[0].frames) f[1] = model.bones[1].localRest; // standing still
    kke::AnimationSet set(model);
    const kke::MantleBake bake = kke::bakeMantle(set, model, 0, 1, true);
    EXPECT_FALSE(bake.ok);
    EXPECT_FALSE(bake.why.empty());
}

// A climb from a hang: the clip starts with the feet on the wall (well
// above the floor), so the pelvis rises less than the climb is high. The
// bake measures the climb by where the feet end, above a standing foot.
TEST(Mantle, BakeMeasuresAHangClimbByTheFeet) {
    kke::ModelData model = climbingModel();
    auto bone = [&](const char* name, int parent, glm::vec3 at) {
        kke::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        model.bones.push_back(b);
    };
    bone("foot_l", 2, glm::vec3(0, -0.9f, 0)); // ankles 0.1 m above the floor at rest
    bone("foot_r", 3, glm::vec3(0, -0.9f, 0));
    for (auto& f : model.animations[0].frames) {
        // Ends 2 m up (hips 1 + 2 = 3, feet at 2.1), starts with the hips 1.8 m up.
        f.push_back(model.bones[4].localRest);
        f.push_back(model.bones[5].localRest);
    }
    const int n = static_cast<int>(model.animations[0].frames.size());
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n - 1);
        model.animations[0].frames[static_cast<size_t>(i)][1] = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.8f + 1.2f * t, 0.5f * t));
    }
    kke::AnimationSet set(model);
    const kke::MantleBake bake = kke::bakeMantle(set, model, 0, 1, false);
    ASSERT_TRUE(bake.ok) << bake.why;
    EXPECT_NEAR(bake.rise, 1.2f, 0.02f);
    EXPECT_NEAR(bake.climb, 2.0f, 0.02f);
    EXPECT_NEAR(bake.asset.down, 2.0f, 0.02f);
}

TEST(Mantle, JsonCarriesTheHangClimb) {
    MantleSet a = MantleSet::defaults();
    a.fromHang.clip = "My_Hang_Climb";
    a.fromHang.down = 2.1f;
    MantleSet b;
    std::string err;
    ASSERT_TRUE(b.fromJson(a.toJson(), &err)) << err;
    EXPECT_EQ(b.fromHang.clip, "My_Hang_Climb");
    EXPECT_NEAR(b.fromHang.down, 2.1f, 1e-5f);
}
