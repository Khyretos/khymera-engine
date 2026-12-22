// The sword form (khy/SwordForm.h; Kees 2026-11-26, the dungeon spar): the guard holds the blade out in front
// toward the other, a cut extends the arm and comes across, and the next cut starts where the last one ended,
// without winding the blade back behind the body first.
#include "khy/SwordForm.h"

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/ModelAsset.h"

#include <gtest/gtest.h>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <filesystem>
#include <vector>

namespace {

TEST(SwordForm, TheGuardHoldsTheBladeOutInFrontNotAcrossTheBody) {
    const khy::SwordKey g = khy::swordGuard();
    EXPECT_GT(g.hand.z, 0.35f) << "the hand out in front of the body";
    EXPECT_GT(g.tip.z, 0.75f) << "the tip toward the other";
    EXPECT_GT(g.tip.y, 0.2f) << "and up, at the throat";
    EXPECT_LT(std::abs(g.tip.x), 0.25f) << "not across the body (Kees: a kick and he cuts himself)";
}

TEST(SwordForm, ACutGoesOneWayAndTheNextStartsWhereItEnded) {
    khy::SwordForm f;
    const float dt = 1.0f / 60.0f;
    auto run = [&](float seconds, std::vector<khy::SwordKey>& out) {
        for (int tStep = 0; float(tStep) * dt < seconds; ++tStep) {
            f.update(dt);
            out.push_back(f.now());
        }
    };
    // From the right: wind-up 0.2, strike 0.1, recovery 0.28 (L1); chained into L2 from the left at its end's third.
    std::vector<khy::SwordKey> first, second;
    f.start(khy::SwingFrom::Right, 0.2f, 0.1f, 0.28f);
    run(0.2f, first);                          // the wind-up, to the chamber
    const size_t strikeFrom = first.size();
    run(0.1f + 0.28f / 3.0f, first);            // the strike and the follow-through
    const khy::SwordKey ended = f.now();
    f.start(khy::SwingFrom::Left, 0.18f, 0.1f, 0.28f);
    run(0.18f, second);
    const size_t secondFrom = second.size();
    run(0.1f + 0.28f / 3.0f, second);
    // The first cut goes right to left and the second left to right, each without turning back (the double movement).
    // (The arm may first reach out, Kees: "you extend your arm out, and then you swing inwards"; once it comes across
    // it does not go back.)
    auto oneWay = [](const std::vector<khy::SwordKey>& keys, size_t from, float sign) {
        int turns = 0;
        bool across = false;
        for (size_t i = from + 1; i < keys.size(); ++i) {
            const float d = sign * (keys[i].hand.x - keys[i - 1].hand.x);
            if (d > 1e-3f) across = true;
            else if (across && d < -0.01f) ++turns;
        }
        return across && turns == 0;
    };
    EXPECT_TRUE(oneWay(first, strikeFrom, -1.0f)) << "the cut from the right goes to the left and stays going";
    EXPECT_TRUE(oneWay(second, secondFrom, 1.0f)) << "the cut from the left goes to the right";
    // The second cut's wind-up is short: it is cocked about where the first stopped.
    khy::SwordKey left[3];
    khy::swordCut(khy::SwingFrom::Left, left);
    EXPECT_LT(glm::length(left[0].hand - ended.hand), 0.35f);
    // Never the blade's tip pointing back past the shoulder during the strike: it goes through the front.
    EXPECT_GT(first[strikeFrom + 5].tip.z, 0.0f);
    EXPECT_GT(second[secondFrom + 5].tip.z, 0.0f);
    // The strike reaches out: the arm extends at contact.
    khy::SwordKey right[3];
    khy::swordCut(khy::SwingFrom::Right, right);
    EXPECT_GT(glm::length(right[1].hand), 0.8f);
    EXPECT_GT(glm::length(left[1].hand), 0.8f);
}

TEST(SwordForm, TheArmPutsTheHandAndTheBladeWhereTheFormSays) {
    const std::filesystem::path file = std::filesystem::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
    if (!std::filesystem::exists(file)) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    const khy::ModelData rig = khy::loadModel(file.string());
    const khy::TwoBoneChain arm = khy::findChain(rig, "upperarm_r", "lowerarm_r", "hand_r");
    ASSERT_TRUE(arm.valid());
    const khy::AnimationSet set(rig);
    khy::Pose pose;
    set.sample(set.find("Sword_Idle"), 0.0f, false, pose);
    const glm::vec3 along(0, 1, 0), edge(1, 0, 0);
    const glm::vec3 F = glm::normalize(khy::modelForward(rig) * glm::vec3(1, 0, 1)), U(0, 1, 0), R = glm::cross(F, U);
    for (const khy::SwordKey& k : { khy::swordGuard(), [] { khy::SwordKey c[3]; khy::swordCut(khy::SwingFrom::Right, c); return c[1]; }() }) {
        std::vector<glm::mat4> bones = khy::poseToModel(rig, pose);
        const glm::vec3 S(bones[static_cast<size_t>(arm.upper)][3]);
        const float L = glm::length(glm::vec3(bones[static_cast<size_t>(arm.lower)][3]) - S) +
                        glm::length(glm::vec3(bones[static_cast<size_t>(arm.end)][3]) - glm::vec3(bones[static_cast<size_t>(arm.lower)][3]));
        khy::applySwordForm(rig, bones, arm, k, along, edge, false, 1.0f);
        const glm::vec3 want = S + (R * k.hand.x + U * k.hand.y + F * k.hand.z) * L;
        EXPECT_LT(glm::length(glm::vec3(bones[static_cast<size_t>(arm.end)][3]) - want), 0.03f) << "the hand on its key: hand " << k.hand.x << " " << k.hand.y << " " << k.hand.z << " L " << L << " reach " << glm::length(want - S);
        const glm::vec3 tip = glm::normalize(glm::mat3(bones[static_cast<size_t>(arm.end)]) * along);
        const glm::vec3 tipWant = glm::normalize(R * k.tip.x + U * k.tip.y + F * k.tip.z);
        EXPECT_GT(glm::dot(tip, tipWant), std::cos(glm::radians(5.0f))) << "the blade along the key";
    }
}

} // namespace
