// Bug 218-34 (Kees 2026-11-23: "the leg animation ... tries to reach out with their legs to some impossible
// positions"): walking or jogging over a single low step, a 5 cm kerb between grass and pavement, up and down.
// The starter player's layers (CharacterIk with the stair gait on, as PlayerBody runs it) over the UAL walk and jog.
#include "kke/AnimPlayer.h"
#include "kke/AnimRig.h"
#include "kke/CharacterIk.h"
#include "kke/MotionLimits.h"
#include "kke/Parse.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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

float angleAt(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 u = glm::normalize(a - b), v = glm::normalize(c - b);
    return glm::degrees(std::acos(glm::clamp(glm::dot(u, v), -1.0f, 1.0f)));
}

struct Kerb {
    float worstStretch = 0.0f;  // the most a leg was stretched, hip to ankle over its length
    float hipsDropSpeed = 0.0f; // m/s the hips went down fastest (over the body's own fall)
    float kneeMin = 180.0f;     // degrees, the most bent knee of a standing leg
    uint64_t twitch = 0;        // frames past the twitch limits
};

// The kerb: `height` m (up; negative: down) at z = 2 along the walk.
Kerb walkKerb(float height, float speedWanted, bool stairGait) {
    kke::AnimationSet set(ual());
    kke::AnimPlayer player(set);
    const float strideWalk = kke::clipStrideSpeed(ual(), set, set.find("Walk_Loop"));
    const float strideJog = kke::clipStrideSpeed(ual(), set, set.find("Jog_Fwd_Loop"));
    kke::AnimState* move = player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", 1.6f }, { "Jog_Fwd_Loop", 3.6f } });
    kke::AnimPlay now;
    now.fade = 0.0f;
    player.play(*move, now);
    kke::CharacterIk ik(ual(), &ual());
    ik.settings().tall.on = true;
    ik.settings().feet.soleSnap = 0.03f;
    ik.settings().tall.height = kke::computeRestPose(ual())[size_t(bone("pelvis"))][3].y;
    ik.settings().stairs.on = stairGait;
    kke::TwitchMeter twitch(ual());
    const glm::vec3 fwd = kke::modelForward(ual());
    const float modelYaw = glm::degrees(std::atan2(fwd.x, fwd.z));
    const float dt = 1.0f / 60.0f;
    auto groundY = [height](float z) { return z < 2.0f ? 0.0f : height; };
    auto query = [&](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        hit = glm::vec3(from.x, groundY(from.z), from.z);
        normal = glm::vec3(0, 1, 0);
        return hit.y <= from.y;
    };
    const int pelvis = bone("pelvis"), thigh[2] = { bone("thigh_l"), bone("thigh_r") }, calf[2] = { bone("calf_l"), bone("calf_r") },
              ankle[2] = { bone("foot_l"), bone("foot_r") };
    const std::vector<glm::mat4> rest = kke::computeRestPose(ual());
    float leg = 0.0f;
    for (int i = 0; i < 2; ++i)
        leg += 0.5f * (glm::length(glm::vec3(rest[size_t(thigh[i])][3] - rest[size_t(calf[i])][3])) +
                       glm::length(glm::vec3(rest[size_t(calf[i])][3] - rest[size_t(ankle[i])][3])));
    Kerb k;
    glm::vec3 pos(0.0f, 0.0f, 1.0f - 1.5f * speedWanted); // a second and a bit of the walk before the measured stretch
    float speed = 0.0f, drawnY = 0.0f, lastPelvis = 0.0f, lastDrawn = 0.0f;
    bool first = true;
    for (int f = 0; f < 60 * 4; ++f) {
        speed = std::min(speedWanted, speed + 16.0f * dt);
        pos.z += speed * dt;
        // The capsule steps up (a character controller's step) and the body follows it over a few frames.
        const float capsuleY = groundY(pos.z);
        drawnY += (capsuleY - drawnY) * (1.0f - std::exp(-14.0f * dt));
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(pos.x, drawnY, pos.z)), glm::radians(-modelYaw), glm::vec3(0, 1, 0));
        move->setParameter(speed);
        const float stride = speed > 2.6f ? strideJog : strideWalk;
        const float at = speed > 2.6f ? 3.6f : 1.6f;
        move->speed = stride > 0.3f ? std::clamp(1.0f + (at / stride - 1.0f) * std::min(1.0f, speed / at), 0.5f, 2.0f) : 1.0f;
        ik.setStairWalk(f > 15, [&](const glm::vec3& top, float, glm::vec3& hit) {
            hit = glm::vec3(top.x, groundY(top.z), top.z);
            return true;
        });
        player.update(dt);
        kke::Pose p = player.pose();
        const kke::Pose clip = p;
        ik.apply(ual(), p, toWorld, query, glm::vec3(0, 0, speed), dt);
        twitch.feed(ual(), clip, p, dt, toWorld);
        if (f < 60 || pos.z < 0.8f || pos.z > 3.4f) { // (a second in: the walk at its pace)
            first = true;
            continue;
        }
        const std::vector<glm::mat4> m = kke::poseToModel(ual(), p);
        const float pelvisY = (toWorld * m[size_t(pelvis)][3]).y;
        // Over the body's own move (the capsule stepping down follows the ground on its own).
        if (!first) k.hipsDropSpeed = std::max(k.hipsDropSpeed, ((lastPelvis - pelvisY) - (lastDrawn - drawnY)) / dt);
        first = false;
        lastPelvis = pelvisY;
        lastDrawn = drawnY;
        for (int i = 0; i < 2; ++i) {
            const glm::vec3 h(toWorld * m[size_t(thigh[i])][3]), kn(toWorld * m[size_t(calf[i])][3]), a(toWorld * m[size_t(ankle[i])][3]);
            k.worstStretch = std::max(k.worstStretch, glm::length(h - a) / leg);
            if (ik.footDown(kke::CharacterIk::Side(i))) k.kneeMin = std::min(k.kneeMin, angleAt(h, kn, a));
        }
    }
    k.twitch = twitch.framesOver();
    return k;
}

void print(const char* name, const Kerb& k) {
    std::printf("[ kerb ] %-28s leg stretched to %.3f of its length at worst, hips down at %.2f m/s at worst, standing knee %.0f deg at most bent, %llu twitch frames\n",
                name, double(k.worstStretch), double(k.hipsDropSpeed), double(k.kneeMin), static_cast<unsigned long long>(k.twitch));
}

} // namespace

TEST(KerbGait, AFiveCentimetreKerbIsWalkedOverLikeFlatGround) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    const Kerb flatWalk = walkKerb(0.0f, 1.6f, true), flatJog = walkKerb(0.0f, 3.6f, true);
    print("flat, walk", flatWalk);
    print("flat, jog", flatJog);
    for (float h : { 0.05f, -0.05f, 0.1f, -0.1f })
        for (float v : { 1.6f, 3.6f }) {
            char name[64];
            std::snprintf(name, sizeof(name), "kerb %+.0f cm, %s", double(h * 100.0f), v < 2.0f ? "walk" : "jog");
            const Kerb k = walkKerb(h, v, !std::getenv("KKE_KERB_NOSTAIR"));
            print(name, k);
            const Kerb& flat = v < 2.0f ? flatWalk : flatJog;
            if (std::getenv("KKE_KERB_REPORT")) continue;
            // Bug 218-34: no leg stretched past the flat walk's (straight is 1.0), the hips no faster down than
            // on flat ground and a step's drop, the standing knee as straight, no more twitches.
            EXPECT_LT(k.worstStretch, std::max(flat.worstStretch + 0.02f, 1.0f)) << name;
            EXPECT_LT(k.hipsDropSpeed, flat.hipsDropSpeed + 0.4f) << name;
            // (A leg stepping onto or off a 10 cm step bends as much as a person's does: 25 degrees more.)
            EXPECT_GT(k.kneeMin, flat.kneeMin - (std::abs(h) > 0.07f ? 25.0f : 15.0f)) << name;
            EXPECT_LE(k.twitch, flat.twitch + (std::abs(h) > 0.07f ? 5u : 3u)) << name;
        }
}
