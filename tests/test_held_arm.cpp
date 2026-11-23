// Bug 218-34 (Kees 2026-11-23): "you don't sway the arm that is holding that ... like a gimbal";
// a two-handed weight "I shift my weight". CharacterIk::holdSteady over the UAL walk: the holding
// hand's swing from the chest, the other hand's, and the pelvis's shift against the weight.
#include "kke/AnimPlayer.h"
#include "kke/AnimRig.h"
#include "kke/CharacterIk.h"
#include "kke/Parse.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace {

const kke::ModelData& ual() {
    static const kke::ModelData m = [] {
        namespace fs = std::filesystem;
        const fs::path p = fs::path(KKE_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
        return fs::exists(p) ? kke::loadModel(p.string()) : kke::ModelData{};
    }();
    return m;
}

int bone(const char* name) {
    for (size_t b = 0; b < ual().bones.size(); ++b)
        if (kke::canonicalBoneName(ual().bones[b].name) == name) return static_cast<int>(b);
    return -1;
}

struct Held {
    float swing[2] = { 0.0f, 0.0f }; // m: how far each hand went about (max - min, from the chest, along the walk)
    float turn[2] = { 0.0f, 0.0f };  // degrees the hand turned at most from its average
    float pelvisSide = 0.0f;         // m: the pelvis's mean shift sideways (+ = to the model's left... measured against no hold)
    float pelvisBack = 0.0f;         // m: and along the walk
};

// Walks 7 s at 1.6 m/s (the last 4.5 measured); `kg[i]` held in hand i (negative: nothing).
Held walk(float kgLeft, float kgRight) {
    kke::AnimationSet set(ual());
    kke::AnimPlayer player(set);
    kke::AnimState* move = player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", 1.6f } });
    kke::AnimPlay now;
    now.fade = 0.0f;
    player.play(*move, now);
    kke::CharacterIk ik(ual(), &ual());
    ik.settings().tall.on = true;
    ik.settings().tall.height = kke::computeRestPose(ual())[size_t(bone("pelvis"))][3].y;
    const glm::vec3 fwd = kke::modelForward(ual());
    const float modelYaw = glm::degrees(std::atan2(fwd.x, fwd.z));
    const float dt = 1.0f / 60.0f;
    auto query = [](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        hit = glm::vec3(from.x, 0.0f, from.z);
        normal = glm::vec3(0, 1, 0);
        return from.y >= 0.0f;
    };
    const int chest = bone("spine_03"), pelvis = bone("pelvis"), hand[2] = { bone("hand_l"), bone("hand_r") };
    Held h;
    float lo[2] = { 1e9f, 1e9f }, hi[2] = { -1e9f, -1e9f };
    glm::vec3 pelvisSum(0.0f);
    std::vector<glm::quat> rots[2];
    int n = 0;
    glm::vec3 pos(0.0f);
    for (int f = 0; f < 60 * 7; ++f) {
        pos.z += 1.6f * dt;
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), pos), glm::radians(-modelYaw), glm::vec3(0, 1, 0));
        move->setParameter(1.6f);
        player.update(dt);
        kke::Pose p = player.pose();
        if (kgLeft >= 0.0f) ik.holdSteady(kke::CharacterIk::Left, kgLeft);
        if (kgRight >= 0.0f) ik.holdSteady(kke::CharacterIk::Right, kgRight);
        ik.apply(ual(), p, toWorld, query, glm::vec3(0, 0, 1.6f), dt);
        if (f < 150) continue; // 2.5 s: settled into the walk and the hold (a heavy item's hand settles slowly)
        const std::vector<glm::mat4> m = kke::poseToModel(ual(), p);
        for (int i = 0; i < 2; ++i) {
            // From the chest, along the walk (the body's frame: the chest's place, the model's turn).
            const float along = glm::dot(glm::vec3(m[size_t(hand[i])][3] - m[size_t(chest)][3]), fwd);
            lo[i] = std::min(lo[i], along);
            hi[i] = std::max(hi[i], along);
            glm::mat3 r(m[size_t(hand[i])]);
            for (int k = 0; k < 3; ++k) r[k] = glm::normalize(r[k]);
            rots[i].push_back(glm::normalize(glm::quat_cast(r)));
        }
        pelvisSum += glm::vec3(m[size_t(pelvis)][3]);
        ++n;
    }
    for (int i = 0; i < 2; ++i) {
        h.swing[i] = hi[i] - lo[i];
        glm::quat mean = rots[i][rots[i].size() / 2];
        for (const glm::quat& q : rots[i]) h.turn[i] = std::max(h.turn[i], glm::degrees(2.0f * std::acos(std::min(1.0f, std::abs(glm::dot(q, mean))))) * 0.5f);
    }
    const glm::vec3 mean = pelvisSum / float(std::max(1, n));
    const glm::vec3 side = glm::normalize(glm::cross(glm::vec3(0, 1, 0), fwd));
    h.pelvisSide = glm::dot(mean, side);
    h.pelvisBack = -glm::dot(mean, fwd);
    return h;
}

void print(const char* name, const Held& h) {
    std::printf("[ held ] %-26s hand swing L %.3f m R %.3f m, hand turn L %.0f R %.0f deg, pelvis side %+.3f m back %+.3f m\n", name, double(h.swing[0]),
                double(h.swing[1]), double(h.turn[0]), double(h.turn[1]), double(h.pelvisSide), double(h.pelvisBack));
}

} // namespace

TEST(HeldArm, AHandHoldingSomethingStopsSwingingAndTheBodyLeansAgainstIt) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    const Held free = walk(-1.0f, -1.0f), light = walk(-1.0f, 1.0f), heavy = walk(-1.0f, 10.0f), both = walk(10.0f, 10.0f);
    print("nothing held", free);
    print("1 kg in the right hand", light);
    print("10 kg in the right hand", heavy);
    print("20 kg in both hands", both);
    // The free walk swings its arms (else the test says nothing).
    ASSERT_GT(free.swing[1], 0.15f);
    // The holding hand: a light item keeps a little of the swing, a heavy one next to none; the other arm swings on.
    EXPECT_LT(light.swing[1], free.swing[1] * 0.45f);
    EXPECT_LT(heavy.swing[1], free.swing[1] * 0.2f);
    EXPECT_GT(heavy.swing[0], free.swing[0] * 0.8f);
    EXPECT_LT(heavy.turn[1], free.turn[1] * 0.5f);
    // The weight shift: away from a heavy item in one hand, about the lever rule's 10 kg x 0.2 m / 85 kg (2-3 cm).
    const float shift = heavy.pelvisSide - free.pelvisSide;
    const float handSide = glm::dot(glm::vec3(kke::computeRestPose(ual())[size_t(bone("hand_r"))][3]), glm::normalize(glm::cross(glm::vec3(0, 1, 0), kke::modelForward(ual()))));
    EXPECT_LT(shift * handSide, 0.0f) << "the pelvis goes away from the weight";
    EXPECT_GT(std::abs(shift), 0.01f);
    EXPECT_LT(std::abs(shift), 0.061f);
    // Both hands: no shift sideways to speak of.
    EXPECT_LT(std::abs(both.pelvisSide - free.pelvisSide), 0.01f);
}
