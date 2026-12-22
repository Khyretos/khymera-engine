// Body contact (khy/BodyContact.h; Kees 2026-12-02): a character's own arms and legs may touch its body, they
// cannot go through it. Five checks on the mannequin the weapon styles are shown on, each with a number: the deepest
// an arm is inside the body through a style's guard and four attacks, as the style places it and with body contact.
#include "khy/BodyContact.h"

#include "khy/AnimRig.h"
#include "khy/ModelAsset.h"
#include "khy/ProceduralAnim.h"
#include "khy/WeaponForm.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

const float kDt = 1.0f / 60.0f;

// The mannequin and its body contact, made once for the five tests.
struct Trainee {
    khy::ModelData rig;
    khy::BodyContact body;
    khy::WeaponFormRig parts;
    std::vector<glm::mat4> rest; // model-space bones of the rest pose
    glm::vec3 along{ 0, 0, 1 }, edge{ 0, -1, 0 };
    float units = 1.0f; // model units in a metre
    double buildMs = 0.0;
    bool ok = false;
};

const Trainee& trainee() {
    static const Trainee t = [] {
        Trainee made;
        const std::filesystem::path path = std::filesystem::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
        if (!std::filesystem::exists(path)) return made;
        made.rig = khy::loadModel(path.string());
        if (!made.rig.isSkinned()) return made;
        const auto t0 = std::chrono::steady_clock::now();
        made.body = khy::BodyContact::build(made.rig);
        made.buildMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        made.parts = khy::weaponFormRig(made.rig);
        made.rest.assign(made.rig.bones.size(), glm::mat4(1.0f));
        for (size_t b = 0; b < made.rig.bones.size(); ++b) {
            const int p = made.rig.bones[b].parent;
            made.rest[b] = p >= 0 ? made.rest[static_cast<size_t>(p)] * made.rig.bones[b].localRest : made.rig.bones[b].localRest;
        }
        made.units = made.body.height() > 10.0f ? 100.0f : 1.0f; // (the mannequin is made in centimetres)
        // The weapon in the main hand: along the body's ahead and edge down as the rest pose holds the hand.
        if (made.parts.valid()) {
            const glm::mat3 hand = glm::mat3(made.rest[static_cast<size_t>(made.parts.arm[1].end)]);
            const glm::mat3 back = glm::inverse(glm::mat3(glm::normalize(hand[0]), glm::normalize(hand[1]), glm::normalize(hand[2])));
            made.along = back * khy::modelForward(made.rig);
            made.edge = back * glm::vec3(0, -1, 0);
        }
        made.ok = made.body.valid() && made.parts.valid();
        return made;
    }();
    return t;
}

struct Depths {
    float before = 0.0f, after = 0.0f; // cm: the deepest an arm is inside the body over the whole run
    float shift = 0.0f;                // cm: the most a hand gave way
    float gripGap = 0.0f;              // cm: the most the second hand was off its grip (with body contact)
    float jump = 0.0f;                 // degrees: the most an elbow's swing changed from one frame to the next
    int frames = 0, framesIn = 0, framesInAfter = 0;
    double usPerFrame = 0.0;
    std::string whereBefore, whereAfter;
};

// A style through its guard and its four attacks, without and with body contact.
Depths runStyle(const char* style) {
    const Trainee& t = trainee();
    Depths out;
    khy::WeaponFormData d;
    std::string why;
    const bool loaded = khy::loadWeaponFormFile(std::filesystem::path(KHY_SOURCE_DIR) / "assets/combat" / (std::string(style) + ".form.json"), d, &why);
    EXPECT_TRUE(loaded) << why;
    if (!loaded) return out;
    const std::vector<int> arms = { t.parts.arm[0].upper, t.parts.arm[0].lower, t.parts.arm[0].end, t.parts.arm[1].upper, t.parts.arm[1].lower, t.parts.arm[1].end };
    khy::WeaponForm form(std::make_shared<const khy::WeaponFormData>(d));
    khy::WeaponFormContactState state;
    const khy::SwingFrom sides[] = { khy::SwingFrom::Left, khy::SwingFrom::Right, khy::SwingFrom::Top, khy::SwingFrom::Thrust };
    float swivelWas[2] = { 0.0f, 0.0f };
    double seconds = 0.0;
    auto frame = [&]() {
        form.update(kDt);
        (void)form.takeAdvance();
        std::vector<glm::mat4> plain = t.rest, kept = t.rest;
        (void)khy::applyWeaponForm(t.rig, plain, t.parts, d, form.now(), t.along, t.edge, false, 1.0f, t.units);
        const auto t0 = std::chrono::steady_clock::now();
        const khy::WeaponFormResult r = khy::applyWeaponForm(t.rig, kept, t.parts, d, form.now(), t.along, t.edge, false, 1.0f, t.units, &t.body, &state);
        seconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        // (Two hands on one weapon are joined by it: each arm is measured without the other hand, as the engine does.)
        auto armsIn = [&](const std::vector<glm::mat4>& bones) {
            if (d.hands < 2) return t.body.deepest(bones, arms);
            const khy::BodyContact::Touch left = t.body.deepest(bones, { arms[0], arms[1], arms[2] }, { arms[5] });
            const khy::BodyContact::Touch right = t.body.deepest(bones, { arms[3], arms[4], arms[5] }, { arms[2] });
            return left.depth >= right.depth ? left : right;
        };
        const khy::BodyContact::Touch touchBefore = armsIn(plain), touchAfter = armsIn(kept);
        const float before = touchBefore.depth / t.units * 100.0f, after = touchAfter.depth / t.units * 100.0f;
        if (before > out.before) out.whereBefore = t.rig.bones[static_cast<size_t>(touchBefore.bone)].name + " in " + t.rig.bones[static_cast<size_t>(touchBefore.inBone)].name;
        if (after > out.after) out.whereAfter = t.rig.bones[static_cast<size_t>(touchAfter.bone)].name + " in " + t.rig.bones[static_cast<size_t>(touchAfter.inBone)].name;
        out.before = std::max(out.before, before);
        out.after = std::max(out.after, after);
        out.shift = std::max(out.shift, r.selfShift / t.units * 100.0f);
        if (r.handUsed[0] && r.handUsed[1]) out.gripGap = std::max(out.gripGap, std::abs(glm::length(r.hand[0] - r.hand[1]) / t.units - std::abs(d.offHand)) * 100.0f);
        for (int s = 0; s < 2; ++s) {
            out.jump = std::max(out.jump, std::abs(r.selfSwivel[s] - swivelWas[s]));
            swivelWas[s] = r.selfSwivel[s];
        }
        ++out.frames;
        out.framesIn += before > 0.0f ? 1 : 0;
        out.framesInAfter += after > 0.0f ? 1 : 0;
    };
    for (int i = 0; i < 30; ++i) frame(); // the guard
    for (const khy::SwingFrom from : sides) {
        form.start(from, 0.3f, 0.12f, 0.36f);
        for (int atStep = 0; float(atStep) * kDt < 0.3f + 0.12f + 0.36f + 0.4f; ++atStep) frame();
    }
    out.usPerFrame = seconds / std::max(out.frames, 1) * 1e6;
    std::printf("[body contact] %-22s deepest an arm is inside the body: %.1f cm as placed (%d of %d frames), %.1f cm with body contact (%d frames); "
                "(deepest: %s; with body contact: %s) a hand gave way %.1f cm at most; second hand off its grip %.2f cm; elbow swing changed %.0f degrees in a frame at most; %.0f millionths of a second a frame\n",
                style, static_cast<double>(out.before), out.framesIn, out.frames, static_cast<double>(out.after), out.framesInAfter, out.whereBefore.c_str(),
                out.whereAfter.empty() ? "none" : out.whereAfter.c_str(), static_cast<double>(out.shift),
                static_cast<double>(out.gripGap), static_cast<double>(out.jump), out.usPerFrame);
    return out;
}

#define NEED_TRAINEE()                                                                                  \
    if (!trainee().ok) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing or without a skin"; \
    (void)0

} // namespace

// 1. Kees's case: the longsword's lower hand reaches its grip through the body. All three longsword styles.
TEST(BodyContact, LongswordTheLowerHandReachesItsGripRoundTheBodyNotThroughIt) {
    NEED_TRAINEE();
    std::printf("[body contact] the mannequin: %zu pieces, made in %.0f ms\n", trainee().body.pieceCount(), trainee().buildMs);
    for (const char* style : { "longsword_high_guard", "longsword_plough", "longsword_ox" }) {
        const Depths d = runStyle(style);
        // Not solved: the worst frame is about halved (7 cm to 3-4 cm). The lower arm crosses the trunk to its grip and
        // the weapon may give way 19 cm at most; the rest is for the style's keys or a longer give (docs/KONTACT.md).
        EXPECT_LE(d.after, d.before * 0.6f) << style;
        EXPECT_LT(d.gripGap, 1.0f) << style; // both hands stay on the weapon
    }
}

// 2. A long shaft across the body: the spear and the halberd.
TEST(BodyContact, SpearAndHalberdTheRearArmStaysOutOfTheRibs) {
    NEED_TRAINEE();
    for (const char* style : { "spear_middle_guard", "halberd_high_guard" }) {
        const Depths d = runStyle(style);
        EXPECT_LE(d.after, std::max(0.5f, d.before * 0.25f)) << style;
        EXPECT_LT(d.gripGap, 1.0f) << style;
    }
}

// 3. One hand on the weapon, the free hand kept on the hip: it rests on the hip, not in it.
TEST(BodyContact, SabreTheFreeHandRestsOnTheHipNotInIt) {
    NEED_TRAINEE();
    const Depths d = runStyle("sabre_hanging_guard");
    EXPECT_LE(d.after, std::max(0.5f, d.before * 0.25f));
}

// 4. The rules themselves, on arms crossed through the chest: joined pieces ignore each other, the rest pose is
// clear, a hand through the chest is found with the way out, and a pair can be switched off and on.
TEST(BodyContact, CrossedArmsJoinedPiecesIgnoreEachOtherTheRestTouch) {
    NEED_TRAINEE();
    const Trainee& t = trainee();
    const khy::TwoBoneChain& L = t.parts.arm[0];
    const khy::TwoBoneChain& R = t.parts.arm[1];
    // Joined at a joint: ignored. Not joined: contact.
    EXPECT_TRUE(t.body.ignored(L.lower, L.upper));
    EXPECT_TRUE(t.body.ignored(L.end, L.lower));
    EXPECT_FALSE(t.body.ignored(L.lower, R.lower));
    EXPECT_FALSE(t.body.ignored(L.end, t.parts.spine[1] >= 0 ? t.parts.spine[1] : t.parts.pelvis));
    if (t.parts.hasLegs()) {
        EXPECT_TRUE(t.body.ignored(t.parts.leg[0].end, t.parts.leg[0].lower));
        EXPECT_FALSE(t.body.ignored(t.parts.leg[0].lower, t.parts.leg[1].lower));
    }
    // The rest pose is clear everywhere.
    EXPECT_FLOAT_EQ(t.body.deepest(t.rest).depth, 0.0f);
    // Each hand to the other shoulder, straight through the chest.
    khy::Pose pose = khy::poseFromModel(t.rig, t.rest);
    std::vector<glm::mat4> world = t.rest;
    const glm::vec3 shoulderL = glm::vec3(world[static_cast<size_t>(L.upper)][3]), shoulderR = glm::vec3(world[static_cast<size_t>(R.upper)][3]);
    const glm::vec3 down(0.0f, -1.0f, 0.0f);
    khy::solveTwoBone(t.rig, pose, L, shoulderR, shoulderL + down, 1.0f, world);
    khy::solveTwoBone(t.rig, pose, R, shoulderL, shoulderR + down, 1.0f, world);
    const khy::BodyContact::Touch arms = t.body.deepest(world, { L.lower, L.end, R.lower, R.end });
    std::printf("[body contact] crossed arms           each hand on the other shoulder through the chest: %.1f cm inside (%s in %s)\n",
                static_cast<double>(arms.depth / t.units * 100.0f), t.rig.bones[static_cast<size_t>(arms.bone)].name.c_str(),
                t.rig.bones[static_cast<size_t>(arms.inBone)].name.c_str());
    EXPECT_GT(arms.depth / t.units, 0.02f);
    EXPECT_NEAR(glm::length(arms.out), 1.0f, 1e-3f);
    // A step along the way out is less deep.
    {
        std::vector<glm::mat4> moved = world;
        for (const int b : { arms.bone }) moved[static_cast<size_t>(b)][3] += glm::vec4(arms.out * (0.5f * arms.depth), 0.0f);
        EXPECT_LT(t.body.deepest(moved, { arms.bone }).depth, arms.depth);
    }
    // A pair switched off is not counted; switched on again it is.
    khy::BodyContact own = t.body;
    own.ignore(arms.bone, arms.inBone);
    EXPECT_TRUE(own.ignored(arms.bone, arms.inBone));
    const khy::BodyContact::Touch without = own.deepest(world, { arms.bone });
    EXPECT_TRUE(without.inBone != arms.inBone || without.depth < arms.depth);
    own.contact(arms.bone, arms.inBone);
    EXPECT_FLOAT_EQ(own.deepest(world, { L.lower, L.end, R.lower, R.end }).depth, arms.depth);
}

// 5. The legs: walking in the guard, one leg passing the other. Measured only (body contact does not move legs yet).
TEST(BodyContact, WalkingInTheGuardTheLegsPassWithoutGoingThroughEachOther) {
    NEED_TRAINEE();
    const Trainee& t = trainee();
    ASSERT_TRUE(t.parts.hasLegs());
    khy::WeaponFormData d;
    std::string why;
    ASSERT_TRUE(khy::loadWeaponFormFile(std::filesystem::path(KHY_SOURCE_DIR) / "assets/combat/longsword_high_guard.form.json", d, &why)) << why;
    const std::vector<int> legs = { t.parts.leg[0].upper, t.parts.leg[0].lower, t.parts.leg[0].end, t.parts.leg[1].upper, t.parts.leg[1].lower, t.parts.leg[1].end };
    khy::WeaponForm form(std::make_shared<const khy::WeaponFormData>(d));
    float worst = 0.0f;
    int frames = 0, in = 0;
    std::string where;
    auto frame = [&]() {
        form.update(kDt);
        (void)form.takeAdvance();
        std::vector<glm::mat4> bones = t.rest;
        (void)khy::applyWeaponForm(t.rig, bones, t.parts, d, form.now(), t.along, t.edge, false, 1.0f, t.units, &t.body);
        const khy::BodyContact::Touch touch = t.body.deepest(bones, legs);
        const float cm = touch.depth / t.units * 100.0f;
        if (cm > worst) {
            worst = cm;
            where = t.rig.bones[static_cast<size_t>(touch.bone)].name + " in " + t.rig.bones[static_cast<size_t>(touch.inBone)].name;
        }
        ++frames;
        in += cm > 0.0f ? 1 : 0;
    };
    // Ahead, to the right, back, turning, then two passing cuts.
    const float moves[][3] = { { 2.0f, 0.0f, 0.0f }, { 0.0f, 2.0f, 0.0f }, { -2.0f, 0.0f, 0.0f }, { 1.5f, -1.5f, 1.0f } };
    for (const auto& m : moves)
        for (int i = 0; i < 90; ++i) {
            form.walk(m[0], m[1], m[2]);
            frame();
        }
    for (const khy::SwingFrom from : { khy::SwingFrom::Top, khy::SwingFrom::Left }) {
        form.walk(0.0f, 0.0f, 0.0f);
        form.start(from, 0.3f, 0.12f, 0.36f);
        for (int i = 0; i < 70; ++i) {
            form.walk(0.0f, 0.0f, 0.0f);
            frame();
        }
    }
    std::printf("[body contact] walking in the guard   deepest a leg is inside the other leg or the body: %.1f cm (%d of %d frames)%s%s\n", static_cast<double>(worst), in,
                frames, where.empty() ? "" : ": ", where.c_str());
    EXPECT_LT(worst, 1.0f);
}
