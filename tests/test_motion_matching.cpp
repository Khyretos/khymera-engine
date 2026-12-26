// Motion matching (task 46d): the database's features, the search, the predicted path and the matcher picking clips.
#include "TimingBudget.h"
#include "khy/AnimPlayer.h"
#include "khy/AnimRig.h"
#include "khy/FootFloor.h"
#include "khy/ModelAsset.h"
#include "khy/MotionMatching.h"
#include "khy/Index.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>

namespace {

using namespace khy;

// A stick figure: root, pelvis 1 m up, two legs (thigh, foot) facing +Z. Clips: stand still, walk at 1.4 m/s, run at
// 4 m/s and step sideways to the right at 1 m/s; the legs swing faster and wider the faster it goes. The root carries
// the travel (root motion).
ModelData figure() {
    ModelData m;
    auto bone = [&](const char* name, int parent, glm::vec3 at) {
        ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        m.bones.push_back(b);
    };
    bone("root", -1, glm::vec3(0));
    bone("pelvis", 0, glm::vec3(0, 1, 0));
    bone("thigh_l", 1, glm::vec3(0.15f, 0, 0));
    bone("foot_l", 2, glm::vec3(0, -1, 0));
    bone("thigh_r", 1, glm::vec3(-0.15f, 0, 0));
    bone("foot_r", 4, glm::vec3(0, -1, 0));
    auto clip = [&](const char* name, glm::vec3 velocity, float swingDeg, float stepsPerSecond) {
        ModelAnimation a;
        a.name = name;
        a.duration = 2.0f;
        a.sampleRate = 30.0f;
        for (int f = 0; f <= 60; ++f) {
            const float t = float(f) / 30.0f;
            const float swing = glm::radians(swingDeg) * std::sin(glm::two_pi<float>() * stepsPerSecond * 0.5f * t);
            std::vector<glm::mat4> frame;
            frame.push_back(glm::translate(glm::mat4(1.0f), velocity * t));
            frame.push_back(m.bones[1].localRest);
            frame.push_back(m.bones[2].localRest * glm::rotate(glm::mat4(1.0f), swing, glm::vec3(1, 0, 0)));
            frame.push_back(m.bones[3].localRest);
            frame.push_back(m.bones[4].localRest * glm::rotate(glm::mat4(1.0f), -swing, glm::vec3(1, 0, 0)));
            frame.push_back(m.bones[5].localRest);
            a.frames.push_back(std::move(frame));
        }
        m.animations.push_back(std::move(a));
    };
    clip("Idle_Loop", glm::vec3(0), 0.0f, 1.0f);
    clip("Walk_Loop", glm::vec3(0, 0, 1.4f), 20.0f, 2.0f);
    clip("Run_Loop", glm::vec3(0, 0, 4.0f), 40.0f, 3.0f);
    clip("Strafe_Right_Loop", glm::vec3(-1.0f, 0, 0), 10.0f, 2.0f); // facing +Z, the right is -X
    return m;
}

struct Rig {
    ModelData model = figure();
    AnimationSet set{ model };
    mm::Database db;
    Rig() {
        set.extractRootMotion(model, 0);
        std::string error;
        EXPECT_TRUE(db.build(set, model, mm::DatabaseOptions{}, error)) << error;
    }
    int clip(const char* name) const { return set.find(name); }
};

// Plays the matcher for some seconds toward a goal and says which clip it ended on.
std::string playToward(Rig& r, mm::Matcher& m, glm::vec2 velocity, float seconds) {
    Pose pose;
    m.setGoal(velocity, glm::vec2(0, 1));
    for (int i = 0; i < int(seconds * 60.0f); ++i) m.update(1.0f / 60.0f, pose);
    return r.set.clipName(m.clip());
}

} // namespace

TEST(MotionMatching, TheDatabaseHoldsEveryFrameOfEveryClip) {
    Rig r;
    ASSERT_TRUE(r.db.ready());
    EXPECT_EQ(r.db.clips().size(), 4u);
    EXPECT_GE(r.db.frameCount(), 4 * 59);
    EXPECT_EQ(r.db.leftFoot(), 3);
    EXPECT_EQ(r.db.rightFoot(), 5);
    EXPECT_EQ(r.db.hips(), 1);
    const int f = r.db.frameOf(r.clip("Walk"), 0.5f);
    ASSERT_GE(f, 0);
    EXPECT_EQ(r.db.entry(f).clip, r.clip("Walk"));
    EXPECT_NEAR(r.db.entry(f).time, 0.5f, 1.0f / 30.0f);
}

TEST(MotionMatching, ThePathAheadIsMeasuredInTheCharactersOwnSpace) {
    Rig r;
    const int trajPos = mm::groupStart(mm::Group::TrajPos), trajDir = mm::groupStart(mm::Group::TrajDir);
    auto ahead = [&](const char* clip) {
        const float* raw = r.db.rawFeatures(r.db.frameOf(r.clip(clip), 0.3f));
        return glm::vec2(raw[trajPos + 4], raw[trajPos + 5]); // one second ahead
    };
    EXPECT_NEAR(glm::length(ahead("Idle")), 0.0f, 0.02f);
    EXPECT_NEAR(ahead("Walk").y, 1.4f, 0.05f); // z: forward
    EXPECT_NEAR(ahead("Walk").x, 0.0f, 0.05f);
    EXPECT_NEAR(ahead("Run").y, 4.0f, 0.1f);
    EXPECT_NEAR(ahead("Strafe").x, 1.0f, 0.05f); // x: the character's right
    // Every clip here faces forward the whole time.
    const float* raw = r.db.rawFeatures(r.db.frameOf(r.clip("Run"), 0.3f));
    EXPECT_NEAR(raw[trajDir + 5], 1.0f, 1e-3f);
    // A running hip moves at the running speed.
    EXPECT_NEAR(raw[mm::groupStart(mm::Group::HipVel) + 2], 4.0f, 0.1f);
}

TEST(MotionMatching, TheSearchFindsTheClipThatMovesAsAsked) {
    Rig r;
    // Ask from the walk's feet for a run's speed and path (as the matcher does once its velocity caught up): a run.
    std::array<float, mm::kFeatures> raw{}, q{};
    std::copy_n(r.db.rawFeatures(r.db.frameOf(r.clip("Walk"), 0.4f)), mm::kFeatures, raw.begin());
    const mm::Trajectory run = mm::predict(glm::vec2(0, 4), glm::vec2(0, 4), glm::vec2(0, 1));
    for (int k = 0; k < 3; ++k) {
        raw[khy::toIndex(mm::groupStart(mm::Group::TrajPos) + 2 * k)] = run.pos[size_t(k)].x;
        raw[khy::toIndex(mm::groupStart(mm::Group::TrajPos) + 2 * k + 1)] = run.pos[size_t(k)].y;
    }
    raw[khy::toIndex(mm::groupStart(mm::Group::HipVel) + 2)] = 4.0f;
    r.db.normalise(raw.data(), q.data());
    std::vector<mm::Match> best;
    best.reserve(3);
    const mm::Match m = r.db.search(q.data(), -1, 0.0f, 0.2f, &best);
    ASSERT_GE(m.frame, 0);
    EXPECT_EQ(r.db.entry(m.frame).clip, r.clip("Run"));
    ASSERT_EQ(best.size(), 3u);
    EXPECT_EQ(best[0].frame, m.frame);
    EXPECT_LE(best[0].cost, best[1].cost);
    EXPECT_LE(best[1].cost, best[2].cost);
    // The groups add up to the whole cost.
    float sum = 0.0f;
    for (float c : m.groupCost) sum += c;
    EXPECT_NEAR(sum, m.cost, 1e-4f);
}

TEST(MotionMatching, TheSearchPassesOverWhereItAlreadyIs) {
    Rig r;
    const int here = r.db.frameOf(r.clip("Walk"), 1.0f);
    const float* q = r.db.features(here);
    EXPECT_EQ(r.db.search(q).frame, here); // itself, cost 0
    const mm::Match m = r.db.search(q, r.clip("Walk"), 1.0f, 0.2f);
    ASSERT_GE(m.frame, 0);
    const mm::Entry& e = r.db.entry(m.frame);
    EXPECT_TRUE(e.clip != r.clip("Walk") || std::abs(e.time - 1.0f) >= 0.2f);
}

TEST(MotionMatching, ThePredictedPathEasesTowardTheGoal) {
    const mm::Trajectory t = mm::predict(glm::vec2(0), glm::vec2(0, 2), glm::vec2(1, 0), 0.25f);
    EXPECT_GT(t.pos[0].y, 0.0f);
    EXPECT_LT(t.pos[0].y, t.pos[1].y);
    EXPECT_LT(t.pos[1].y, t.pos[2].y);
    EXPECT_LT(t.pos[2].y, 2.0f);  // it started from standing
    EXPECT_GT(t.pos[2].y, 1.2f);  // but mostly got there in a second
    EXPECT_GT(t.dir[2].x, t.dir[0].x); // turning toward the right-hand goal facing
    EXPECT_NEAR(glm::length(t.dir[1]), 1.0f, 1e-4f);
}

TEST(MotionMatching, TheMatcherPicksIdleWalkAndRunFromTheGoal) {
    Rig r;
    mm::Matcher m;
    m.start(r.set, r.db);
    EXPECT_EQ(playToward(r, m, glm::vec2(0, 4.0f), 2.0f), "Run_Loop");
    EXPECT_EQ(playToward(r, m, glm::vec2(0, 1.4f), 2.0f), "Walk_Loop");
    EXPECT_EQ(playToward(r, m, glm::vec2(0, 0.0f), 2.0f), "Idle_Loop");
    EXPECT_EQ(playToward(r, m, glm::vec2(1.0f, 0.0f), 2.0f), "Strafe_Right_Loop");
    EXPECT_GT(m.jumps(), 3u);
    EXPECT_GT(m.searches(), m.jumps());
    // Running, it moves the character forward at the run's speed.
    playToward(r, m, glm::vec2(0, 4.0f), 2.0f);
    Pose pose;
    m.update(0.1f, pose);
    EXPECT_EQ(pose.size(), r.model.bones.size());
    EXPECT_NEAR(m.travel().z, 0.4f, 0.05f);
}

TEST(MotionMatching, AModelWithoutFeetIsRefused) {
    ModelData m;
    ModelBone b;
    b.name = "root";
    m.bones.push_back(b);
    ModelAnimation a;
    a.name = "Idle";
    a.duration = 1.0f;
    a.frames.assign(31, { glm::mat4(1.0f) });
    m.animations.push_back(a);
    AnimationSet set(m);
    mm::Database db;
    std::string error;
    EXPECT_FALSE(db.build(set, m, mm::DatabaseOptions{}, error));
    EXPECT_NE(error.find("feet"), std::string::npos) << error;
    EXPECT_FALSE(db.ready());
}

TEST(MotionMatching, ACustomStateGivesItsTravelToTheRootMotion) {
    Rig r;
    AnimPlayer p(r.set);
    mm::Matcher m;
    m.start(r.set, r.db);
    m.setGoal(glm::vec2(0, 4.0f), glm::vec2(0, 1));
    AnimState* s = p.customState("match", [&](float dt, Pose& out) { m.update(dt, out); }, 1.0f, [&] { return m.travel(); });
    ASSERT_NE(s, nullptr);
    p.play(*s);
    float z = 0.0f;
    for (int i = 0; i < 120; ++i) {
        p.update(1.0f / 60.0f);
        z += p.rootMotion().z;
    }
    EXPECT_GT(z, 4.0f); // two seconds, most of them running
}

// Task 46d-b: the UAL mannequin's own loops, as the recipe plays them (in place, paced by their feet). After a sprint the
// matcher has to drop to a jog about as soon as it rises from a jog to a sprint (the PC's re-film: it stayed in the
// sprint for the whole 2.5 s jog step, while speeding up took 0.1 s).
TEST(MotionMatching, OnTheMannequinSlowingDownIsAsQuickAsSpeedingUp) {
    const std::string file = "assets/animations/UAL1_Standard.fbx";
    if (!std::filesystem::exists(file)) GTEST_SKIP() << file << " is not here (assets are out of git)";
    ModelData model = loadModel(file);
    AnimationSet set(model);
    mm::DatabaseOptions opt;
    for (const char* name : { "Idle_Loop", "Walk_Loop", "Jog_Fwd_Loop", "Sprint_Loop" }) {
        const int c = set.find(name);
        ASSERT_GE(c, 0) << name;
        opt.clips.push_back(c);
    }
    mm::Database db;
    std::string error;
    ASSERT_TRUE(db.build(set, model, opt, error)) << error;
    mm::Matcher m;
    m.start(set, db);
    Pose pose;
    // Seconds until it plays `clip`, giving it up to 2.5 s (the recipe's step).
    auto secondsTo = [&](float speed, const char* clip) {
        m.setGoal(glm::vec2(0.0f, speed), glm::vec2(0.0f, 1.0f));
        for (int i = 0; i < 150; ++i) {
            if (m.clip() == set.find(clip)) return float(i) / 60.0f;
            m.update(1.0f / 60.0f, pose);
        }
        return 99.0f;
    };
    // In place, paced by the planted foot (46d-c): walk, jog and sprint get faster in turn, the sprint about 8.9 m/s
    // (its toe strikes and slides back that fast; averaging every frame gave 3.9 and a foot that slid).
    const float walk = glm::length(db.pace(set.find("Walk_Loop"))), jog = glm::length(db.pace(set.find("Jog_Fwd_Loop"))),
                sprint = glm::length(db.pace(set.find("Sprint_Loop")));
    EXPECT_GT(walk, 0.5f);
    EXPECT_GT(jog, walk + 2.0f);
    EXPECT_GT(sprint, jog + 2.0f);
    // Asked more than the sprint goes, the matcher's velocity stops at the fastest clip.
    EXPECT_NEAR(db.topSpeed(), sprint, 0.3f);
    secondsTo(jog, "Jog_Fwd_Loop");
    for (int i = 0; i < 150; ++i) m.update(1.0f / 60.0f, pose); // settled in the jog
    const float up = secondsTo(sprint + 1.0f, "Sprint_Loop");
    const uint64_t before = m.jumps();
    for (int i = 0; i < 150; ++i) m.update(1.0f / 60.0f, pose);
    EXPECT_LE(m.jumps() - before, 3u); // settled in the sprint: it doesn't twitch between frames
    const float down = secondsTo(jog, "Jog_Fwd_Loop");
    EXPECT_LT(up, 0.6f);
    EXPECT_LT(down, 0.6f);
}

// Task 46d-d: the body rule "no clipping". A jump from the jog into the sprint blends the old pose into the new one, and
// that blend bent a leg so the toes went 15 cm under the floor in the recipe. keepFeetAboveFloor lifts the body just
// enough: after it, no ankle or ball is lower than the clips ever put it.
TEST(MotionMatching, OnTheMannequinNoFootGoesUnderTheFloor) {
    const std::string file = "assets/animations/UAL1_Standard.fbx";
    if (!std::filesystem::exists(file)) GTEST_SKIP() << file << " is not here (assets are out of git)";
    ModelData model = loadModel(file);
    AnimationSet set(model);
    mm::DatabaseOptions opt;
    for (const char* name : { "Idle_Loop", "Walk_Loop", "Jog_Fwd_Loop", "Sprint_Loop" }) opt.clips.push_back(set.find(name));
    mm::Database db;
    std::string error;
    ASSERT_TRUE(db.build(set, model, opt, error)) << error;
    ASSERT_GE(db.leftBall(), 0);
    EXPECT_GT(db.ankleFloor(), db.ballFloor()); // the ankle sits above the sole, the ball nearly on it
    mm::Matcher m;
    m.start(set, db);
    Pose pose;
    std::vector<glm::mat4> locals, world;
    auto lowest = [&](float* ankle, float* ball) {
        poseToLocals(pose, locals);
        world.resize(model.bones.size());
        for (size_t b = 0; b < model.bones.size() && b < locals.size(); ++b) {
            const int p = model.bones[b].parent;
            world[b] = p >= 0 && size_t(p) < b ? world[size_t(p)] * locals[b] : locals[b];
        }
        *ankle = std::min(world[size_t(db.leftFoot())][3].y, world[size_t(db.rightFoot())][3].y);
        *ball = std::min(world[size_t(db.leftBall())][3].y, world[size_t(db.rightBall())][3].y);
    };
    float most = 0.0f, worstAnkle = 1e9f, worstBall = 1e9f;
    const float jog = glm::length(db.pace(set.find("Jog_Fwd_Loop"))), sprint = glm::length(db.pace(set.find("Sprint_Loop")));
    for (float speed : { 0.0f, 0.9f, jog, sprint, jog, 0.0f }) {
        m.setGoal(glm::vec2(0.0f, speed), glm::vec2(0.0f, 1.0f));
        for (int i = 0; i < 150; ++i) {
            m.update(1.0f / 60.0f, pose);
            most = std::max(most, mm::keepFeetAboveFloor(model, db, pose));
            float ankle = 0.0f, ball = 0.0f;
            lowest(&ankle, &ball);
            worstAnkle = std::min(worstAnkle, ankle - db.ankleFloor());
            worstBall = std::min(worstBall, ball - db.ballFloor());
        }
    }
    EXPECT_GE(worstAnkle, -0.002f);
    EXPECT_GE(worstBall, -0.002f);
    EXPECT_GT(most, 0.01f); // the jog-to-sprint blend did put a foot under the floor: the lift is what kept it out
}

// Task 46d-e: every animated character keeps its feet above the floor (khy/FootFloor.h), not only a matched one.
TEST(FootFloor, OnTheMannequinClipsAreLeftAloneAndASunkPoseIsLifted) {
    const std::string file = "assets/animations/UAL1_Standard.fbx";
    if (!std::filesystem::exists(file)) GTEST_SKIP() << file << " is not here (assets are out of git)";
    ModelData model = loadModel(file);
    const FootFloor floor(model);
    ASSERT_TRUE(floor.usable());
    // Swimming isn't standing (its feet go a metre under where the others' lowest is), nor is the jump's loop in the air
    // (its toes point 8 cm under the floor while the body is at standing height): they are left out.
    for (size_t c = 0; c < model.animations.size(); ++c) {
        const std::string& name = model.animations[c].name;
        if (name.find("Swim") != std::string::npos || name.find("Jump_Loop") != std::string::npos) {
            EXPECT_TRUE(floor.offFloor(int(c))) << name;
        } else if (name.find("Walk_Loop") != std::string::npos || name.find("Sprint") != std::string::npos) {
            EXPECT_FALSE(floor.offFloor(int(c))) << name;
        }
    }
    // The clips themselves: most are never lifted; a few whose own toes dip a little under the ground (the walk's
    // toe-off) are held up by those centimetres, never more.
    std::vector<glm::mat4> locals;
    int lifted = 0, frames = 0;
    for (size_t c = 0; c < model.animations.size(); ++c)
        for (size_t f = 0; f < model.animations[c].frames.size() && !floor.offFloor(int(c)); f += 7) {
            locals = model.animations[c].frames[f];
            locals.resize(model.bones.size());
            const float up = floor.lift(model, locals);
            EXPECT_LT(up, 0.04f) << model.animations[c].name << " frame " << f;
            lifted += up > 0.0f ? 1 : 0;
            ++frames;
        }
    EXPECT_LT(lifted * 10, frames); // under a tenth of the frames
    // The whole rest pose 20 cm into the ground: lifted back out, by about 20 cm.
    const int hips = [&] {
        for (size_t b = 0; b < model.bones.size(); ++b)
            if (canonicalBoneName(model.bones[b].name) == "pelvis") return int(b);
        return -1;
    }();
    ASSERT_GE(hips, 0);
    locals.assign(model.bones.size(), glm::mat4(1.0f));
    for (size_t b = 0; b < model.bones.size(); ++b) locals[b] = model.bones[b].localRest;
    std::vector<glm::mat4> world(model.bones.size());
    auto hipsY = [&] {
        for (size_t b = 0; b < model.bones.size(); ++b) {
            const int p = model.bones[b].parent;
            world[b] = p >= 0 ? world[size_t(p)] * locals[b] : locals[b];
        }
        return world[size_t(hips)][3].y;
    };
    const float standing = hipsY();
    const int parent = model.bones[size_t(hips)].parent;
    const glm::mat3 toLocal = parent >= 0 ? glm::inverse(glm::mat3(world[size_t(parent)])) : glm::mat3(1.0f);
    locals[size_t(hips)][3] += glm::vec4(toLocal * glm::vec3(0.0f, -0.2f, 0.0f), 0.0f);
    EXPECT_NEAR(hipsY(), standing - 0.2f, 1e-3f);
    const float lift = floor.lift(model, locals);
    EXPECT_GT(lift, 0.1f);
    EXPECT_GE(hipsY(), standing - 0.2f + lift - 1e-3f);
    EXPECT_FLOAT_EQ(floor.lift(model, locals), 0.0f); // out of the floor now: nothing more to do
}

// A blend halfway between the jog and the sprint (what a speed mixer plays): the legs are bent by both, and the
// floor check sees the result. Cheap enough for a crowd: a thousand characters well under a millisecond.
TEST(FootFloor, OnTheMannequinABlendStaysOutOfTheFloorAndCostsLittle) {
    const std::string file = "assets/animations/UAL1_Standard.fbx";
    if (!std::filesystem::exists(file)) GTEST_SKIP() << file << " is not here (assets are out of git)";
    ModelData model = loadModel(file);
    AnimationSet set(model);
    const FootFloor floor(model);
    const int jog = set.find("Jog_Fwd_Loop"), sprint = set.find("Sprint_Loop");
    ASSERT_GE(jog, 0);
    ASSERT_GE(sprint, 0);
    Pose a, b, mixed;
    std::vector<glm::mat4> locals, world(model.bones.size());
    float lifted = 0.0f;
    std::array<int, 4> bones{ -1, -1, -1, -1 }; // ankle l, ankle r, ball l, ball r: FootFloor::floors()' order
    const char* names[] = { "foot_l", "foot_r", "ball_l", "ball_r" };
    for (size_t k = 0; k < 4; ++k)
        for (size_t i = 0; i < model.bones.size(); ++i)
            if (bones[k] < 0 && canonicalBoneName(model.bones[i].name) == names[k]) bones[k] = int(i); // the first, as FootFloor
    for (int bone : bones) ASSERT_GE(bone, 0);
    int calls = 0;
    for (int tStep = 0; float(tStep) * (1.0f / 60.0f) < 2.0f; ++tStep) {
        const float t = float(tStep) * (1.0f / 60.0f);
        set.sample(jog, t, true, a);
        set.sample(sprint, t, true, b);
        blendPoses(a, b, 0.5f, mixed);
        poseToLocals(mixed, locals);
        lifted = std::max(lifted, floor.lift(model, locals));
        ++calls;
        // After the lift no ankle or ball is under its floor.
        for (size_t k = 0; k < model.bones.size(); ++k) {
            const int p = model.bones[k].parent;
            world[k] = p >= 0 ? world[size_t(p)] * locals[k] : locals[k];
        }
        for (size_t k = 0; k < 4; ++k) EXPECT_GE(world[size_t(bones[k])][3].y, floor.floors()[k] - 1e-3f) << k << " at " << t;
    }
    // The cost alone: lift() on one pose, a thousand times.
    float sum = 0.0f;
    const double perThousand = khy_test::fastestRun(5, [&] {
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 1000; ++i) sum += floor.lift(model, locals);
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    });
    std::printf("[ floor ] a thousand floor checks: %.2f ms\n", perThousand); // 7 ms in the cloud's Debug build; Release is several times faster
    EXPECT_LT(perThousand, khy_test::timingLimitMs(2.0) * khy_test::machineSlownessNow(khy_test::kReferenceLoopMs)) << "a thousand characters' floor checks";
    EXPECT_GE(sum, 0.0f);
    EXPECT_GE(lifted, 0.0f);
    EXPECT_GT(calls, 100);
}
