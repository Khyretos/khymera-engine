#include "khy/CharacterIk.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>

// khy::CharacterIk on the UAL mannequin (CC0, shipped in assets/animations):
// hands on an edge overhead, a foot planted on a wall, the lean into
// speeding up, contacts fading back to the clip.

namespace {

using khy::CharacterIk;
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

Pose idlePose(const khy::AnimationSet& set) {
    Pose p = set.restPose();
    for (size_t i = 0; i < ual().animations.size(); ++i)
        if (const std::string& n = ual().animations[i].name; n == "Idle_Loop" || n.ends_with("|Idle_Loop")) {
            set.sample(static_cast<int>(i), 0.0f, true, p);
            break;
        }
    return p;
}

int bone(const char* name) {
    for (size_t b = 0; b < ual().bones.size(); ++b)
        if (khy::canonicalBoneName(ual().bones[b].name) == name) return static_cast<int>(b);
    return -1;
}

glm::vec3 at(const Pose& p, int b) { return glm::vec3(khy::poseToModel(ual(), p)[static_cast<size_t>(b)][3]); }

// Flat floor at y = 0.
bool floor0(const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
    hit = glm::vec3(from.x, 0.0f, from.z);
    normal = glm::vec3(0, 1, 0);
    return true;
}

} // namespace

TEST(CharacterIk, HandsReachAnEdgeOverheadWithTheShoulderUp) {
    NEED_UAL();
    khy::AnimationSet set(ual());
    CharacterIk ik(ual(), &ual());
    ASSERT_TRUE(ik.valid());
    ASSERT_GE(ik.arm(CharacterIk::Left).clavicle, 0);
    const glm::vec3 fwd = khy::modelForward(ual());
    const glm::vec3 left = glm::normalize(glm::cross(glm::vec3(0, 1, 0), fwd));
    const int handL = bone("hand_l"), handR = bone("hand_r"), upperL = bone("upperarm_l");
    const float shoulderBefore = at(idlePose(set), upperL).y;
    // An edge 1.85 m up (within reach of the idle pose's shoulders), 0.3 m
    // in front: hands shoulder-width apart on it.
    const glm::vec3 edge = fwd * 0.3f + glm::vec3(0, 1.85f, 0);
    Pose p;
    for (int i = 0; i < 90; ++i) { // the contacts fade in over the frames
        p = idlePose(set);
        ik.hand(CharacterIk::Left, edge + left * 0.2f);
        ik.hand(CharacterIk::Right, edge - left * 0.2f);
        ik.apply(ual(), p, glm::mat4(1.0f), floor0, glm::vec3(0.0f), 1.0f / 60.0f);
    }
    EXPECT_GT(ik.handWeight(CharacterIk::Left), 0.99f);
    EXPECT_LT(glm::length(at(p, handL) - (edge + left * 0.2f)), 0.03f);
    EXPECT_LT(glm::length(at(p, handR) - (edge - left * 0.2f)), 0.03f);
    EXPECT_GT(at(p, upperL).y, shoulderBefore + 0.02f); // the girdle lifted with the arm
    for (int s = 0; s < 2; ++s)
        EXPECT_LT(khy::armPenetration(khy::poseToModel(ual(), p), ik.arm(static_cast<CharacterIk::Side>(s)), ik.bodyShape()), 0.02f);

    // Let go: back to the clip.
    for (int i = 0; i < 90; ++i) {
        p = idlePose(set);
        ik.apply(ual(), p, glm::mat4(1.0f), floor0, glm::vec3(0.0f), 1.0f / 60.0f);
    }
    EXPECT_EQ(ik.handWeight(CharacterIk::Left), 0.0f);
    EXPECT_LT(glm::length(at(p, handL) - at(idlePose(set), handL)), 0.01f);
}

// A hand on an edge with a rotation: the palm goes down onto the top, the
// fingers point in over it (the starter game's corner grip).
TEST(CharacterIk, HandTurnsPalmDownFingersInOnAnEdge) {
    NEED_UAL();
    const int hand = bone("hand_l"), mid = bone("middle_01_l"), idx = bone("index_01_l"), pky = bone("pinky_01_l");
    if (mid < 0 || idx < 0 || pky < 0) GTEST_SKIP() << "no finger bones";
    khy::AnimationSet set(ual());
    CharacterIk ik(ual(), &ual());
    const glm::vec3 fwd = khy::modelForward(ual());
    const glm::vec3 left = glm::normalize(glm::cross(glm::vec3(0, 1, 0), fwd));
    const glm::vec3 edge = fwd * 0.35f + glm::vec3(0, 1.75f, 0) + left * 0.2f;
    auto axes = [&](const Pose& p, glm::vec3& f, glm::vec3& n) {
        const std::vector<glm::mat4> w = khy::poseToModel(ual(), p);
        auto pos = [&](int b) { return glm::vec3(w[static_cast<size_t>(b)][3]); };
        f = glm::normalize(pos(mid) - pos(hand));
        n = glm::normalize(glm::cross(f, glm::normalize(pos(idx) - pos(pky)))); // out of a left palm
    };
    Pose p;
    for (int i = 0; i < 90; ++i) {
        p = idlePose(set);
        glm::vec3 f, n;
        axes(p, f, n);
        auto basis = [](glm::vec3 x, glm::vec3 y) {
            x = glm::normalize(x);
            y = glm::normalize(y - x * glm::dot(x, y));
            return glm::mat3(x, y, glm::cross(x, y));
        };
        glm::mat3 r(khy::poseToModel(ual(), p)[static_cast<size_t>(hand)]);
        for (int k = 0; k < 3; ++k) r[k] = glm::normalize(r[k]);
        const glm::quat rot = glm::normalize(glm::quat_cast(basis(fwd, glm::vec3(0, -1, 0)) * glm::transpose(basis(f, n))) * glm::quat_cast(r));
        ik.hand(CharacterIk::Left, edge, std::nullopt, rot);
        ik.apply(ual(), p, glm::mat4(1.0f), floor0, glm::vec3(0.0f), 1.0f / 60.0f);
    }
    glm::vec3 f, n;
    axes(p, f, n);
    EXPECT_LT(glm::length(at(p, hand) - edge), 0.03f);
    EXPECT_GT(glm::dot(f, fwd), 0.7f);                // fingers in
    EXPECT_GT(glm::dot(n, glm::vec3(0, -1, 0)), 0.7f); // palm down
}

// Hanging from a ledge: the ball of the foot against the wall in front.
TEST(CharacterIk, FootPlantsOnAWall) {
    NEED_UAL();
    khy::AnimationSet set(ual());
    CharacterIk ik(ual(), &ual());
    const glm::vec3 fwd = khy::modelForward(ual());
    const glm::vec3 left = glm::normalize(glm::cross(glm::vec3(0, 1, 0), fwd));
    const int footL = bone("foot_l");
    const glm::vec3 wall = fwd * 0.35f + left * 0.1f + glm::vec3(0, 0.45f, 0); // on the wall's face
    Pose p;
    for (int i = 0; i < 90; ++i) {
        p = idlePose(set);
        ik.feetOnGround(false);
        ik.foot(CharacterIk::Left, wall, -fwd);
        ik.apply(ual(), p, glm::mat4(1.0f), floor0, glm::vec3(0.0f), 1.0f / 60.0f);
    }
    const glm::vec3 ankle = at(p, footL);
    // Off the wall by the ankle's height above the sole, at the contact.
    EXPECT_LT(glm::dot(ankle - wall, fwd), -0.02f);
    EXPECT_GT(glm::dot(ankle - wall, fwd), -0.2f);
    EXPECT_NEAR(ankle.y, wall.y, 0.08f);
}

// Speeding up forward: the chest leans forward, a little; standing still
// it comes back upright.
// Off the ground the feet's pull fades (no pop), unless asked to switch
// at once: a climb's clip places the feet itself, and a fading pull drags
// the rising body down toward the floor it left.
TEST(CharacterIk, FeetOffTheGroundFadeOrSwitchAtOnce) {
    CharacterIk ik;
    EXPECT_FLOAT_EQ(ik.groundWeight(), 1.0f);
    ik.feetOnGround(false);
    EXPECT_FLOAT_EQ(ik.groundWeight(), 1.0f); // fades from the next apply on
    ik.feetOnGround(false, true);
    EXPECT_FLOAT_EQ(ik.groundWeight(), 0.0f);
    ik.feetOnGround(true, true);
    EXPECT_FLOAT_EQ(ik.groundWeight(), 1.0f);
}

TEST(CharacterIk, LeansIntoSpeedingUp) {
    NEED_UAL();
    khy::AnimationSet set(ual());
    CharacterIk ik(ual(), &ual());
    const glm::vec3 fwd = khy::modelForward(ual());
    const int chest = bone("spine_03"), pelvis = bone("pelvis");
    const glm::vec3 upright = at(idlePose(set), chest) - at(idlePose(set), pelvis);
    Pose p;
    float speed = 0.0f;
    for (int i = 0; i < 20; ++i) {
        speed += 8.0f / 60.0f; // 8 m/s^2
        p = idlePose(set);
        ik.apply(ual(), p, glm::mat4(1.0f), floor0, fwd * speed, 1.0f / 60.0f);
    }
    const glm::vec3 leaning = at(p, chest) - at(p, pelvis);
    EXPECT_GT(glm::dot(leaning - upright, fwd), 0.01f);
    EXPECT_LE(glm::length(ik.leanDegrees()), ik.settings().maxLean + 1e-3f);
    for (int i = 0; i < 120; ++i) {
        p = idlePose(set);
        ik.apply(ual(), p, glm::mat4(1.0f), floor0, fwd * speed, 1.0f / 60.0f);
    }
    EXPECT_LT(glm::length(ik.leanDegrees()), 0.2f);
}

// The editor's Procedural animation page finds every body through CharacterIk::live() (Kees 2026-12-06): a copy or a
// moved body is listed, an assignment keeps the list as it was, and a body gone is no longer listed.
TEST(CharacterIk, EveryLiveBodyIsListedForTheEditor) {
    auto listed = [](const khy::CharacterIk* b) {
        const std::vector<khy::CharacterIk*> all = khy::CharacterIk::live();
        return std::count(all.begin(), all.end(), b);
    };
    const size_t before = khy::CharacterIk::live().size();
    {
        khy::CharacterIk a;
        EXPECT_EQ(listed(&a), 1);
        khy::CharacterIk b = a;
        const khy::CharacterIk* const movedFrom = &b; // a moved body is still a body
        khy::CharacterIk c = std::move(b);
        EXPECT_EQ(listed(movedFrom), 1);
        EXPECT_EQ(listed(&c), 1);
        a = c;
        EXPECT_EQ(khy::CharacterIk::live().size(), before + 3);
        a.settings().balance.aheadMax = 0.2f; // what a slider on the page does
        EXPECT_FLOAT_EQ(khy::CharacterIk::live()[before]->settings().balance.aheadMax, 0.2f);
    }
    EXPECT_EQ(khy::CharacterIk::live().size(), before);
}

// G351 EP-6: the Procedural animation page saves a body's settings with the game and every body takes them back.
TEST(CharacterIk, SettingsGoThroughTheSavedFileUnchanged) {
    khy::CharacterIk::Settings s;
    s.balance.aheadMax = 0.27f;
    s.stairs.on = !s.stairs.on;
    s.stairs.minRisers = 4;
    s.feet.maxDrop = 0.61f;
    s.gestures.slopeMaxLean = 7.5f; // G879: the gestures' numbers are saved too
    s.gestures.wallTouch = false;
    const std::string file = khy::CharacterIk::settingsToJson(s);
    khy::CharacterIk::Settings back;
    std::string why = "unset";
    ASSERT_TRUE(khy::CharacterIk::settingsFromJson(file, back, &why));
    EXPECT_EQ(why, "");
    EXPECT_FLOAT_EQ(back.balance.aheadMax, 0.27f);
    EXPECT_EQ(back.stairs.on, s.stairs.on);
    EXPECT_EQ(back.stairs.minRisers, 4);
    EXPECT_FLOAT_EQ(back.feet.maxDrop, 0.61f);
    EXPECT_FLOAT_EQ(back.gestures.slopeMaxLean, 7.5f);
    EXPECT_FALSE(back.gestures.wallTouch);
    // Every field is in the file, under its own key, and the keys are unique.
    for (const auto& f : khy::CharacterIk::settingFields()) {
        EXPECT_NE(file.find(std::string("\"") + f.key + "\""), std::string::npos) << f.key;
        EXPECT_EQ(khy::CharacterIk::settingField(f.key), &f) << f.key;
        EXPECT_EQ(int(f.number != nullptr) + int(f.flag != nullptr) + int(f.whole != nullptr), 1) << f.key;
    }
}

TEST(CharacterIk, ASavedFileSetsOnlyWhatItNamesAndSaysWhatItSkipped) {
    khy::CharacterIk::Settings s;
    const float lean = s.lean;
    std::string why;
    ASSERT_TRUE(khy::CharacterIk::settingsFromJson(R"({ "tall.reach": 0.9, "tall.on": 3, "nope": 1 })", s, &why));
    EXPECT_FLOAT_EQ(s.tall.reach, 0.9f);
    EXPECT_EQ(s.tall.on, khy::CharacterIk::Settings{}.tall.on); // a number where on/off goes: skipped
    EXPECT_FLOAT_EQ(s.lean, lean);
    EXPECT_NE(why.find("tall.on"), std::string::npos);
    EXPECT_NE(why.find("nope"), std::string::npos);
    EXPECT_FALSE(khy::CharacterIk::settingsFromJson("[1, 2]", s, &why));
    EXPECT_FALSE(khy::CharacterIk::settingsFromJson("{ broken", s, &why));
}

// G404 (stairs proof 15 fps, "pelvis -19 to -21 cm in a frame" at the top tread running up): the stair gait stops at once
// when the body leaves the ground, and the hips' stair raise (stairMaxRaise, 15 cm) went with it in one frame. It is
// now eased out (CharacterIk::stairLetGo): the stairs proof's pass is under 3 cm a frame at 60 fps, 6 cm at 15.
TEST(CharacterIk, TheHipsStairRaiseEasesOutWhenTheGaitStopsAtOnce) {
    const khy::CharacterIk::Settings s;
    for (const float fps : { 60.0f, 30.0f, 15.0f }) {
        const float dt = 1.0f / fps, most = fps >= 60.0f ? 0.03f : 0.06f;
        float left = -s.stairMaxRaise, worst = 0.0f, t = 0.0f;
        while (left != 0.0f && t < 2.0f) {
            const float next = khy::CharacterIk::stairLetGoStep(left, dt, s.stairRiseHalfLife);
            worst = std::max(worst, std::abs(next - left));
            EXPECT_LE(std::abs(next), std::abs(left));
            left = next;
            t += dt;
        }
        EXPECT_LT(worst, most) << fps << " fps";
        EXPECT_EQ(left, 0.0f) << fps << " fps: gone within 2 s";
        EXPECT_GT(t, 0.2f) << fps << " fps: not in a frame or two";
    }
    EXPECT_EQ(khy::CharacterIk::stairLetGoStep(0.05f, 0.0f, 0.12f), 0.05f); // a paused frame keeps it
}
