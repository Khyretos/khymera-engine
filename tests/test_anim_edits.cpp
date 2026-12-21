// Clip edits (khy/AnimEdits.h): fixes, trims and joint limits laid over a
// clip when AnimationSet samples it, the editor_animation.json file, the
// checker, and the edits reaching a named player (khy/LiveWatch.h).
#include "TestEnv.h"
#include "khy/AnimCompress.h"
#include "khy/Parse.h"
#include "khy/AnimEdits.h"
#include "khy/AnimRig.h"
#include "khy/AnimPlayer.h"
#include "khy/LiveWatch.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

namespace {

// Two bones: "upperarm_l" with "lowerarm_l" a metre up +y from it.
khy::ModelData rig() {
    khy::ModelData m;
    khy::ModelBone a;
    a.name = "upperarm_l";
    m.bones.push_back(a);
    khy::ModelBone b;
    b.name = "lowerarm_l";
    b.parent = 0;
    b.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    m.bones.push_back(b);
    return m;
}

// A clip of `frames` frames at 30 a second: the first bone turned about x by
// `angle(frame)` degrees and moved along x by frame/30 metres.
khy::ModelAnimation clip(const std::string& name, int frames, float (*angle)(int)) {
    khy::ModelAnimation a;
    a.name = name;
    a.sampleRate = 30.0f;
    a.duration = float(frames - 1) / 30.0f;
    for (int f = 0; f < frames; ++f) {
        const glm::mat4 first = glm::translate(glm::mat4(1.0f), glm::vec3(float(f) / 30.0f, 0.0f, 0.0f)) *
                                glm::mat4_cast(glm::angleAxis(glm::radians(angle(f)), glm::vec3(1.0f, 0.0f, 0.0f)));
        a.frames.push_back({ first, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f)) });
    }
    return a;
}

float still(int) { return 0.0f; }
float jumps(int f) { return f < 10 ? 0.0f : 60.0f; }      // 60 degrees between frames 9 and 10
float over(int f) { return f >= 5 && f <= 8 ? 100.0f + float(f) : 0.0f; } // past a 90 degree swing at 5..8, worst at 8

float turnedDegrees(const glm::quat& q) { return glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(q.w)))); }

} // namespace

TEST(AnimEdits, FixWeightEasesInAndOut) {
    khy::BoneFix f;
    f.from = 10.0f;
    f.to = 20.0f;
    f.easeIn = 4.0f;
    f.easeOut = 2.0f;
    EXPECT_FLOAT_EQ(f.weight(5.0f), 0.0f);
    EXPECT_FLOAT_EQ(f.weight(6.0f), 0.0f);
    EXPECT_FLOAT_EQ(f.weight(8.0f), 0.5f); // halfway into the ease
    EXPECT_FLOAT_EQ(f.weight(10.0f), 1.0f);
    EXPECT_FLOAT_EQ(f.weight(15.0f), 1.0f);
    EXPECT_FLOAT_EQ(f.weight(21.0f), 0.5f);
    EXPECT_FLOAT_EQ(f.weight(22.5f), 0.0f);
    f.easeIn = 0.0f; // no ease: on at `from`
    EXPECT_FLOAT_EQ(f.weight(9.99f), 0.0f);
    EXPECT_FLOAT_EQ(f.weight(10.0f), 1.0f);
}

TEST(AnimEdits, FileRoundTripsAndKeepsWhatItHadWhenDamaged) {
    khy::AnimEdits e;
    khy::ClipEdit& c = e.clips["Armature|Walk_Loop"];
    c.trimStart = 2.0f;
    c.trimEnd = 27.0f;
    c.marks.push_back({ 17.0f, "left elbow cracks", true });
    c.marks.push_back({ 3.0f, "heel down", false });
    khy::BoneFix f;
    f.bone = "lowerarm_l";
    f.from = 15.0f;
    f.to = 19.0f;
    f.turn = glm::vec3(0.0f, 0.0f, -12.5f);
    f.move = glm::vec3(0.0f, 0.01f, 0.0f);
    f.enabled = false;
    f.note = "less bend";
    c.fixes.push_back(f);
    e.limits["lowerarm_l"] = khy::JointLimit{ 150.0f, 90.0f, true };

    const std::filesystem::path dir = khy_test::tempRoot() / "khy_anim_edits_test";
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = khy::AnimEdits::fileIn(dir);
    EXPECT_EQ(file.filename(), "editor_animation.json");
    std::string why;
    ASSERT_TRUE(e.save(file, &why)) << why;
    khy::AnimEdits back;
    ASSERT_TRUE(back.load(file, &why)) << why;
    EXPECT_TRUE(back == e);
    const khy::ClipEdit* bc = back.clip("Armature|Walk_Loop");
    ASSERT_NE(bc, nullptr);
    ASSERT_EQ(bc->fixes.size(), 1u);
    EXPECT_EQ(bc->fixes[0].bone, "lowerarm_l");
    EXPECT_FALSE(bc->fixes[0].enabled);
    EXPECT_FLOAT_EQ(bc->fixes[0].turn.z, -12.5f);
    EXPECT_TRUE(bc->marks[0].problem);
    EXPECT_TRUE(back.limit("lowerarm_l").enforce);
    // A bone with none set: the default.
    EXPECT_EQ(back.limit("thigh_r"), khy::defaultJointLimit("thigh_r"));

    { std::ofstream(file) << "{ not json"; }
    EXPECT_FALSE(back.load(file, &why));
    EXPECT_NE(why.find("editor_animation.json"), std::string::npos);
    EXPECT_TRUE(back == e); // unchanged

    std::filesystem::remove(file);
    EXPECT_TRUE(back.load(file, &why)); // no file: no edits
    EXPECT_TRUE(back.clips.empty());
    std::filesystem::remove_all(dir);
}

TEST(AnimEdits, FixIsLaidOverTheClipWhereItIs) {
    khy::ModelData m = rig();
    m.animations.push_back(clip("Wave", 31, still));
    khy::AnimationSet set(m);
    khy::AnimEdits e;
    khy::BoneFix f;
    f.bone = "upperarm_l";
    f.from = 10.0f;
    f.to = 20.0f;
    f.easeIn = f.easeOut = 0.0f;
    f.turn = glm::vec3(0.0f, 0.0f, 90.0f);
    f.move = glm::vec3(0.0f, 0.5f, 0.0f);
    e.clips["Wave"].fixes.push_back(f);
    EXPECT_EQ(khy::applyAnimEdits(set, m, e), 1u);
    ASSERT_NE(set.clipLayer(0), nullptr);

    khy::Pose p;
    set.sample(0, 15.0f / 30.0f, false, p);
    EXPECT_NEAR(turnedDegrees(p[0].r), 90.0f, 0.01f);
    EXPECT_NEAR(p[0].t.y, 0.5f, 1e-5f);
    EXPECT_NEAR(turnedDegrees(p[1].r), 0.0f, 0.01f); // other bones as they were
    set.sample(0, 5.0f / 30.0f, false, p);
    EXPECT_NEAR(turnedDegrees(p[0].r), 0.0f, 0.01f);
    set.sample(0, 15.0f / 30.0f, false, p, khy::AnimationSet::Layers::None); // as authored
    EXPECT_NEAR(turnedDegrees(p[0].r), 0.0f, 0.01f);

    // Turned off: the clip loses its layer.
    e.clips["Wave"].fixes[0].enabled = false;
    EXPECT_EQ(khy::applyAnimEdits(set, m, e), 0u);
    EXPECT_EQ(set.clipLayer(0), nullptr);
    // A bone the rig hasn't: left out.
    e.clips["Wave"].fixes[0].enabled = true;
    e.clips["Wave"].fixes[0].bone = "tail_01";
    EXPECT_EQ(khy::applyAnimEdits(set, m, e), 0u);
}

namespace {

// A symmetric pair of arms off a pelvis: upper arms 0.2 m to each side, forearms 0.3 m further out.
khy::ModelData twoArms() {
    khy::ModelData m;
    auto bone = [&](const char* name, int parent, glm::vec3 at) {
        khy::ModelBone b;
        b.name = name;
        b.parent = parent;
        b.localRest = glm::translate(glm::mat4(1.0f), at);
        m.bones.push_back(b);
    };
    bone("pelvis", -1, { 0.0f, 1.0f, 0.0f });
    bone("upperarm_l", 0, { 0.2f, 0.4f, 0.0f });
    bone("lowerarm_l", 1, { 0.3f, 0.0f, 0.0f });
    bone("upperarm_r", 0, { -0.2f, 0.4f, 0.0f });
    bone("lowerarm_r", 3, { -0.3f, 0.0f, 0.0f });
    return m;
}

glm::vec3 worldOf(const khy::ModelData& m, const khy::Pose& p, int bone) {
    std::vector<glm::mat4> locals;
    khy::poseToLocals(p, locals);
    glm::mat4 w(1.0f);
    std::vector<int> chain;
    for (int b = bone; b >= 0; b = m.bones[size_t(b)].parent) chain.insert(chain.begin(), b);
    for (int b : chain) w = w * locals[size_t(b)];
    return glm::vec3(w[3]);
}

} // namespace

// A mirrored clip (khy::mirrorAnimation, Chaos Buddies' "<clip>_Mirrored") without fixes of its own takes those of
// the clip it mirrors, mirrored: the right arm's fix lands on the left arm of the mirror (coordinator 2026-11-28).
TEST(AnimEdits, MirroredClipTakesTheOriginalsFixesMirrored) {
    khy::ModelData m = twoArms();
    khy::ModelAnimation jab;
    jab.name = "Jab";
    jab.sampleRate = 30.0f;
    jab.duration = 1.0f;
    for (int f = 0; f <= 30; ++f) {
        std::vector<glm::mat4> frame;
        frame.reserve(m.bones.size());
        for (const khy::ModelBone& b : m.bones) frame.push_back(b.localRest);
        frame[3] = frame[3] * glm::mat4_cast(glm::angleAxis(glm::radians(float(f)), glm::vec3(0, 0, 1))); // the right arm rises
        jab.frames.push_back(frame);
    }
    khy::ModelAnimation mirrored = khy::mirrorAnimation(m, jab);
    EXPECT_EQ(mirrored.mirrorOf, "Jab");
    mirrored.name = "Jab_Mirrored"; // the game's own name for it
    m.animations = { jab, mirrored };
    khy::AnimationSet set(m);

    khy::Pose plainMirror;
    set.sample(1, 0.5f, false, plainMirror);
    khy::AnimEdits e;
    khy::BoneFix f;
    f.bone = "upperarm_r";
    f.from = 0.0f;
    f.to = 30.0f;
    f.easeIn = f.easeOut = 0.0f;
    f.turn = glm::vec3(0.0f, 40.0f, 0.0f); // swung forward
    e.clips["Jab"].fixes.push_back(f);
    EXPECT_EQ(khy::applyAnimEdits(set, m, e), 2u); // the jab and its mirror
    ASSERT_NE(set.clipLayer(1), nullptr);

    khy::Pose fixed, fixedMirror;
    set.sample(0, 0.5f, false, fixed);
    set.sample(1, 0.5f, false, fixedMirror);
    // The mirror's left forearm is where the fixed jab's right one is, reflected through the middle (x to -x).
    const glm::vec3 right = worldOf(m, fixed, 4), left = worldOf(m, fixedMirror, 2);
    EXPECT_NEAR(left.x, -right.x, 1e-4f);
    EXPECT_NEAR(left.y, right.y, 1e-4f);
    EXPECT_NEAR(left.z, right.z, 1e-4f);
    EXPECT_GT(glm::length(left - worldOf(m, plainMirror, 2)), 0.05f); // the fix moved it
    // The mirror's right arm is the jab's untouched left one: the fix did not land there.
    EXPECT_LT(glm::length(worldOf(m, fixedMirror, 4) - worldOf(m, plainMirror, 4)), 1e-4f);

    // Fixes of its own win.
    e.clips["Jab_Mirrored"].fixes.push_back(f);
    khy::applyAnimEdits(set, m, e);
    ASSERT_NE(set.clipLayer(1), nullptr);
    EXPECT_EQ(set.clipLayer(1)->mirror, nullptr);
}

TEST(AnimEdits, TrimPlaysTheRangeAndLoopsInsideIt) {
    khy::ModelData m = rig();
    m.animations.push_back(clip("Run", 61, still)); // 2 s; the first bone at x = time
    khy::AnimationSet set(m);
    khy::AnimEdits e;
    e.clips["Run"].trimStart = 15.0f;
    e.clips["Run"].trimEnd = 45.0f;
    khy::applyAnimEdits(set, m, e);
    EXPECT_NEAR(set.duration(0), 1.0f, 1e-5f);
    EXPECT_NEAR(set.fullDuration(0), 2.0f, 1e-5f);
    khy::Pose p;
    set.sample(0, 0.0f, true, p);
    EXPECT_NEAR(p[0].t.x, 0.5f, 1e-4f);
    set.sample(0, 1.25f, true, p); // wraps inside the trim
    EXPECT_NEAR(p[0].t.x, 0.75f, 1e-4f);
    set.sample(0, 5.0f, false, p); // held at the trim's end
    EXPECT_NEAR(p[0].t.x, 1.5f, 1e-4f);
    set.sample(0, 0.0f, true, p, khy::AnimationSet::Layers::None);
    EXPECT_NEAR(p[0].t.x, 0.0f, 1e-4f);
    // An open end: to the clip's end.
    e.clips["Run"].trimEnd = -1.0f;
    khy::applyAnimEdits(set, m, e);
    EXPECT_NEAR(set.duration(0), 1.5f, 1e-5f);
    // Packed clips trim the same way.
    khy::AnimationSet packed(m);
    packed.compress(khy::AnimCompressionOptions{});
    khy::applyAnimEdits(packed, m, e);
    packed.sample(0, 0.25f, false, p);
    EXPECT_NEAR(p[0].t.x, 0.75f, 2e-3f);
}

TEST(AnimEdits, JointAnglesAndClamp) {
    const glm::quat rest(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 axis(0.0f, 1.0f, 0.0f);
    const glm::quat bend = glm::angleAxis(glm::radians(100.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::quat twist = glm::angleAxis(glm::radians(-50.0f), axis);
    khy::JointAngles a = khy::jointAngles(rest, bend * twist, axis);
    EXPECT_NEAR(a.swing, 100.0f, 0.05f);
    EXPECT_NEAR(a.twist, 50.0f, 0.05f);
    khy::JointLimit lim;
    lim.swing = 60.0f;
    lim.twist = 30.0f;
    const glm::quat held = khy::clampJoint(rest, bend * twist, axis, lim);
    a = khy::jointAngles(rest, held, axis);
    EXPECT_NEAR(a.swing, 60.0f, 0.05f);
    EXPECT_NEAR(a.twist, 30.0f, 0.05f);
    // Twist keeps its side, swing its direction.
    const glm::quat t = glm::normalize(glm::inverse(glm::angleAxis(glm::radians(60.0f), glm::vec3(1.0f, 0.0f, 0.0f))) * held);
    EXPECT_LT(t.y * t.w, 0.0f);
    // Inside the limit: untouched, from any rest.
    const glm::quat r2 = glm::angleAxis(glm::radians(30.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const glm::quat in = r2 * glm::angleAxis(glm::radians(20.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    EXPECT_EQ(khy::clampJoint(r2, in, axis, lim), in);
    EXPECT_NEAR(khy::jointAngles(r2, in, axis).swing, 20.0f, 0.05f);
}

TEST(AnimEdits, EnforcedLimitHoldsInGameOnly) {
    khy::ModelData m = rig();
    m.animations.push_back(clip("Over", 20, over));
    khy::AnimationSet set(m);
    khy::AnimEdits e;
    e.limits["upperarm_l"] = khy::JointLimit{ 90.0f, 180.0f, true };
    khy::applyAnimEdits(set, m, e);
    ASSERT_NE(set.limitLayer(), nullptr);
    khy::Pose p;
    set.sample(0, 8.0f / 30.0f, false, p);
    EXPECT_NEAR(turnedDegrees(p[0].r), 90.0f, 0.05f);
    set.sample(0, 8.0f / 30.0f, false, p, khy::AnimationSet::Layers::NoLimits);
    EXPECT_NEAR(turnedDegrees(p[0].r), 108.0f, 0.05f);
    // Not enforced: flagged by the checker only.
    e.limits["upperarm_l"].enforce = false;
    khy::applyAnimEdits(set, m, e);
    EXPECT_EQ(set.limitLayer(), nullptr);
}

TEST(AnimEdits, DefaultsAndBoneAxis) {
    EXPECT_FLOAT_EQ(khy::defaultJointLimit("lowerarm_l").swing, 160.0f);
    EXPECT_FLOAT_EQ(khy::defaultJointLimit("mixamorig:LeftForeArm").swing, 160.0f); // by canonical name
    EXPECT_FLOAT_EQ(khy::defaultJointLimit("pelvis").swing, 180.0f);
    EXPECT_FLOAT_EQ(khy::defaultJointLimit("Prop_Socket").twist, 180.0f);
    const khy::ModelData m = rig();
    const glm::vec3 a0 = khy::boneAxis(m, 0), a1 = khy::boneAxis(m, 1);
    EXPECT_NEAR(a0.y, 1.0f, 1e-5f); // towards its child
    EXPECT_NEAR(a1.y, 1.0f, 1e-5f); // no child: on from its parent
}

TEST(AnimEdits, CheckerFindsJumpsAndLimitRuns) {
    khy::ModelData m = rig();
    m.animations.push_back(clip("Jumps", 20, jumps));
    m.animations.push_back(clip("Over", 20, over));
    m.animations.push_back(clip("Still", 20, still));
    khy::AnimationSet set(m);
    khy::AnimEdits e;
    std::vector<khy::ClipFinding> f = khy::checkClip(set, m, 0, e);
    ASSERT_EQ(f.size(), 1u);
    EXPECT_EQ(f[0].kind, khy::ClipFinding::Kind::Jump);
    EXPECT_EQ(f[0].frame, 10);
    EXPECT_EQ(f[0].bone, 0);
    EXPECT_NEAR(f[0].amount, 60.0f, 0.1f);

    e.limits["upperarm_l"] = khy::JointLimit{ 90.0f, 180.0f, false };
    f = khy::checkClip(set, m, 1, e);
    int limits = 0;
    for (const khy::ClipFinding& x : f)
        if (x.kind == khy::ClipFinding::Kind::Limit) {
            ++limits;
            EXPECT_EQ(x.frame, 8); // the run's worst
            EXPECT_NEAR(x.amount, 18.0f, 0.1f);
            EXPECT_FALSE(x.twist);
        }
    EXPECT_EQ(limits, 1);
    khy::CheckOptions each;
    each.mergeRuns = false;
    limits = 0;
    for (const khy::ClipFinding& x : khy::checkClip(set, m, 1, e, each)) limits += x.kind == khy::ClipFinding::Kind::Limit;
    EXPECT_EQ(limits, 4);
    // A fix that takes the jump out: nothing left.
    khy::BoneFix fix;
    fix.bone = "upperarm_l";
    fix.from = 10.0f;
    fix.to = 19.0f;
    fix.easeIn = 0.0f;
    fix.easeOut = 0.0f;
    fix.turn = glm::vec3(-60.0f, 0.0f, 0.0f);
    e.clips["Jumps"].fixes.push_back(fix);
    khy::applyAnimEdits(set, m, e);
    EXPECT_TRUE(khy::checkClip(set, m, 0, e).empty());
    EXPECT_TRUE(khy::checkClip(set, m, 2, e).empty());
}

TEST(AnimEdits, NamedPlayerGetsTheEdits) {
    khy::ModelData m = rig();
    m.animations.push_back(clip("Run", 61, still));
    khy::AnimationSet set(m);
    khy::AnimPlayer player(set);
    khy::AnimState* run = player.clipState(0);
    ASSERT_NE(run, nullptr);
    EXPECT_NEAR(run->length(), 2.0f, 1e-5f);
    {
        khy::watch::Scope scope;
        scope.watch("Runner", player, 0, &set, &m);
        auto edits = std::make_shared<khy::AnimEdits>();
        edits->clips["Run"].trimEnd = 30.0f;
        khy::watch::setAnimEdits(edits);
        EXPECT_NE(set.clipLayer(0), nullptr);
        EXPECT_NEAR(run->length(), 1.0f, 1e-5f);
        // Taken off again.
        khy::watch::setAnimEdits(nullptr);
        EXPECT_EQ(set.clipLayer(0), nullptr);
        EXPECT_NEAR(run->length(), 2.0f, 1e-5f);
        // Edits set before a player is named reach it when it is.
        khy::watch::setAnimEdits(edits);
        khy::AnimationSet other(m);
        khy::AnimPlayer second(other);
        scope.watch("Second", second, 0, &other, &m);
        EXPECT_NE(other.clipLayer(0), nullptr);
        khy::watch::setAnimEdits(nullptr);
        scope.clear();
    }
    EXPECT_TRUE(khy::watch::players().empty());
}

// The default limits on a real library: clips made by an animator stay inside
// them (a limit that flags good clips would teach you to ignore it), and the
// rest pose's bone axes are found for every bone.
TEST(AnimEdits, RealClipsPassTheDefaultLimits) {
    namespace fs = std::filesystem;
    const fs::path file = fs::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
    if (!fs::exists(file)) GTEST_SKIP() << file << " missing";
    const khy::ModelData model = khy::loadModel(file.string());
    khy::AnimationSet set(model);
    const khy::AnimEdits none;
    size_t limits = 0, jumps = 0;
    std::string worst;
    float worstAmount = 0.0f;
    for (size_t c = 0; c < set.clipCount(); ++c) {
        khy::CheckOptions opt;
        if (const char* j = std::getenv("KHY_CHECK_JUMP")) opt.jumpDegrees = float(khy::toDouble(j));
        if (const char* r = std::getenv("KHY_CHECK_RATIO")) opt.jumpRatio = float(khy::toDouble(r));
        for (const khy::ClipFinding& f : khy::checkClip(set, model, int(c), none, opt)) {
            (f.kind == khy::ClipFinding::Kind::Limit ? limits : jumps) += 1;
            if (std::getenv("KHY_CHECK_LIST"))
                std::printf("  %s f%d %s %s %.1f\n", set.clipName(int(c)).c_str(), f.frame, model.bones[size_t(f.bone)].name.c_str(),
                            f.kind == khy::ClipFinding::Kind::Jump ? "jump" : f.twist ? "twist" : "swing", double(f.amount));
            if (f.kind == khy::ClipFinding::Kind::Limit && f.amount > worstAmount) {
                worstAmount = f.amount;
                worst = set.clipName(int(c)) + " frame " + std::to_string(f.frame) + " " + model.bones[size_t(f.bone)].name + (f.twist ? " twist" : " swing");
            }
        }
    }
    std::printf("[ check ] %zu clips: %zu past a default limit (worst %.1f deg: %s), %zu jumps\n", set.clipCount(), limits, double(worstAmount), worst.c_str(), jumps);
    EXPECT_LE(limits, 3u);  // a few, on the wildest clips at most
    EXPECT_LE(jumps, 20u);  // UAL1's Jump_Start snaps the right hand shut on frame 1 (13 finger bones); a few sprint and roll snaps
}

// The clip viewer's turning handle (task 54): a drag about the bone's own axes lands in the fix's x y z degrees, and the
// degrees turn the bone the same way the drag did.
TEST(AnimEdits, TurnAfterAddsADragAboutTheBonesOwnAxes) {
    using namespace khy;
    const glm::vec3 z = turnAfter(glm::vec3(0.0f), glm::angleAxis(glm::radians(30.0f), glm::vec3(0, 0, 1)));
    EXPECT_NEAR(z.x, 0.0f, 1e-3f);
    EXPECT_NEAR(z.y, 0.0f, 1e-3f);
    EXPECT_NEAR(z.z, 30.0f, 1e-3f);
    const glm::vec3 x = turnAfter(glm::vec3(10.0f, 0.0f, 0.0f), glm::angleAxis(glm::radians(20.0f), glm::vec3(1, 0, 0)));
    EXPECT_NEAR(x.x, 30.0f, 1e-3f);
    // Any start and any drag: the new degrees make the same turn as the old turn followed by the drag.
    const glm::vec3 start(12.0f, -25.0f, 40.0f);
    const glm::quat drag = glm::angleAxis(glm::radians(35.0f), glm::normalize(glm::vec3(0.3f, 1.0f, -0.5f)));
    const glm::vec3 after = turnAfter(start, drag);
    const glm::quat want = glm::quat(glm::radians(start)) * drag, got = glm::quat(glm::radians(after));
    EXPECT_GT(std::abs(glm::dot(want, got)), 0.99999f);
    EXPECT_EQ(turnAfter(glm::vec3(0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f)), glm::vec3(0.0f)); // no drag, no -0
}

// Task 46b: windows and contacts moved in the clip viewer are kept in frames and laid over the baked track.
TEST(AnimEdits, WarpWindowsAndContactsMovedByHand) {
    khy::WarpTrack t;
    t.clip = "Armature|SafetyVault";
    t.sampleRate = 30.0f;
    t.path.assign(61, glm::vec3(0.0f)); // 2 s
    t.windows = { { "frontLedge", 0.0f, 0.3f }, { "backLedge", 0.3f, 0.8f } };
    t.contacts = { { khy::WarpHandL, 0.3f, 0.6f, glm::vec3(0.0f) }, { khy::WarpHandL, 1.0f, 1.2f, glm::vec3(0.0f) } };
    khy::AnimEdits edits;
    khy::ClipEdit& e = edits.clips[t.clip];
    e.warpWindows = { { "frontLedge", 0, 0.0f, 12.0f }, { "backFloor", 0, 30.0f, 45.0f } };
    e.warpContacts = { { "handL", 1, 27.0f, 39.0f }, { "footR", 0, 1.0f, 2.0f } }; // footR has none: skipped
    EXPECT_FALSE(e.empty());

    khy::AnimEdits back;
    ASSERT_TRUE(back.fromJson(edits.toJson()));
    EXPECT_EQ(back.clips[t.clip].warpWindows, e.warpWindows);
    EXPECT_EQ(back.clips[t.clip].warpContacts, e.warpContacts);

    const auto baked = std::make_shared<const khy::WarpTrack>(t);
    const auto edited = khy::editedWarp(baked, &back);
    ASSERT_NE(edited, baked);
    ASSERT_NE(edited->window("frontLedge"), nullptr);
    EXPECT_FLOAT_EQ(edited->window("frontLedge")->end, 0.4f);
    ASSERT_NE(edited->window("backFloor"), nullptr); // added
    EXPECT_FLOAT_EQ(edited->window("backFloor")->start, 1.0f);
    EXPECT_FLOAT_EQ(edited->window("backLedge")->end, 0.8f); // untouched
    EXPECT_FLOAT_EQ(edited->contacts[0].start, 0.3f);        // the first handL contact is untouched
    EXPECT_FLOAT_EQ(edited->contacts[1].start, 0.9f);        // the second moved: frames 27..39
    EXPECT_FLOAT_EQ(edited->contacts[1].end, 1.3f);
    EXPECT_EQ(khy::editedWarp(baked, nullptr), baked);       // no edits: the baked track itself
}

// A fix made on a clip shows on its mirrored copy ("<clip>_Mirrored", khy::mirrorAnimation), on the other side's
// bone and turning the other way: the mirrored clip with the mirrored fix is the mirror of the fixed clip.
TEST(AnimEdits, AMirroredCopyTakesItsClipsFixesMirrored) {
    khy::ModelData m;
    khy::ModelBone pelvis;
    pelvis.name = "pelvis";
    m.bones.push_back(pelvis);
    khy::ModelBone l;
    l.name = "thigh_l";
    l.parent = 0;
    l.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(0.1f, 0, 0)) * glm::rotate(glm::mat4(1.0f), glm::radians(80.0f), glm::vec3(0, 0, 1));
    m.bones.push_back(l);
    khy::ModelBone r = l;
    r.name = "thigh_r";
    r.localRest = glm::translate(glm::mat4(1.0f), glm::vec3(-0.1f, 0, 0)) * glm::rotate(glm::mat4(1.0f), glm::radians(-80.0f), glm::vec3(0, 0, 1));
    m.bones.push_back(r);
    khy::ModelAnimation kick;
    kick.name = "Kick";
    kick.sampleRate = 30.0f;
    kick.duration = 1.0f;
    for (int f = 0; f < 31; ++f)
        kick.frames.push_back({ glm::mat4(1.0f), m.bones[1].localRest * glm::rotate(glm::mat4(1.0f), glm::radians(float(f) * 1.5f), glm::vec3(1, 0, 0)),
                                m.bones[2].localRest });
    m.animations.push_back(kick);
    khy::ModelAnimation mir = khy::mirrorAnimation(m, kick);
    mir.name = "Kick_Mirrored";
    m.animations.push_back(mir);
    khy::AnimationSet set(m);
    khy::AnimEdits e;
    khy::BoneFix fix;
    fix.bone = "thigh_l";
    fix.from = 0.0f;
    fix.to = 30.0f;
    fix.easeIn = fix.easeOut = 0.0f;
    fix.turn = glm::vec3(10.0f, 25.0f, -15.0f);
    fix.move = glm::vec3(0.02f, 0.05f, 0.03f);
    e.clips["Kick"].fixes.push_back(fix);
    EXPECT_EQ(khy::applyAnimEdits(set, m, e), 2u) << "the mirrored copy is layered too";

    // the fixed clip as frames, mirrored by mirrorAnimation: what the mirrored copy should play
    khy::Pose p;
    set.sample(0, 0.5f, false, p);
    khy::ModelAnimation fixed;
    fixed.name = "Fixed";
    std::vector<glm::mat4> frame;
    for (const auto& b : p) frame.push_back(glm::translate(glm::mat4(1.0f), b.t) * glm::mat4_cast(b.r));
    fixed.frames.push_back(frame);
    const khy::ModelAnimation want = khy::mirrorAnimation(m, fixed);
    set.sample(1, 0.5f, false, p);
    for (size_t b = 0; b < 3; ++b) {
        const glm::mat4 got = glm::translate(glm::mat4(1.0f), p[b].t) * glm::mat4_cast(p[b].r);
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 4; ++k) EXPECT_NEAR(got[c][k], want.frames[0][b][c][k], 1e-4f) << "bone " << b << " " << c << "," << k;
    }
    // edits of its own win
    e.clips["Kick_Mirrored"].marks.push_back({ 3.0f, "a note", false });
    EXPECT_EQ(khy::applyAnimEdits(set, m, e), 1u);
}

// Events placed on a clip in the Animation Studio (G157): saved with the clip's edits, laid on its layer as a fraction of
// the clip as played (a trim moves them, one trimmed away is left out), and fired by a player that plays the clip.
TEST(AnimEdits, ClipEventsSaveAndFireOnThePlayer) {
    khy::AnimEdits e;
    khy::ClipEdit& run = e.clips["Run"];
    run.events = { { 45.0f, "footstep_r" }, { 15.0f, "footstep_l" }, { 5.0f, "cut" } };
    run.sortEvents();
    EXPECT_EQ(run.events.front().name, "cut");
    EXPECT_FALSE(run.empty());
    EXPECT_FALSE(run.changesPose()); // an event is not a change to the pose
    khy::AnimEdits back;
    ASSERT_TRUE(back.fromJson(e.toJson()));
    EXPECT_TRUE(back == e);
    ASSERT_EQ(back.clip("Run")->events.size(), 3u);
    EXPECT_EQ(back.clip("Run")->events[1].name, "footstep_l");
    // A nameless event in the file is skipped.
    khy::AnimEdits odd;
    ASSERT_TRUE(odd.fromJson(R"({"clips":{"Run":{"events":[{"frame":3,"name":""},{"frame":-2,"name":"x"}]}}})"));
    ASSERT_EQ(odd.clip("Run")->events.size(), 1u);
    EXPECT_EQ(odd.clip("Run")->events[0].frame, 0.0f);

    khy::ModelData m = rig();
    m.animations.push_back(clip("Run", 61, still)); // 2 s at 30 a second
    khy::AnimationSet set(m);
    run.trimStart = 10.0f; // plays frames 10..60: "cut" at 5 is trimmed away
    khy::applyAnimEdits(set, m, e);
    const khy::ClipLayer* layer = set.clipLayer(0);
    ASSERT_NE(layer, nullptr);
    ASSERT_EQ(layer->events.size(), 2u);
    EXPECT_NEAR(layer->events[0].at, 5.0f / 50.0f, 1e-4f);
    EXPECT_NEAR(layer->events[1].at, 35.0f / 50.0f, 1e-4f);

    khy::AnimPlayer player(set);
    ASSERT_NE(player.play(0), nullptr);
    std::vector<std::string> heard;
    for (int i = 0; i < 100; ++i) { // 2 s: once round the trimmed clip (50 frames, 1.67 s) and a bit
        player.update(1.0f / 50.0f);
        for (const khy::AnimPlayer::Fired& f : player.events())
            if (!f.end) heard.push_back(f.name);
    }
    ASSERT_GE(heard.size(), 3u);
    EXPECT_EQ(heard[0], "footstep_l");
    EXPECT_EQ(heard[1], "footstep_r");
    EXPECT_EQ(heard[2], "footstep_l"); // round again
}
