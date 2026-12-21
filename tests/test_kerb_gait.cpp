// Bug 218-34 (Kees 2026-11-23: "the leg animation ... tries to reach out with their legs to some impossible
// positions"): walking or jogging over a single low step, a 5 cm kerb between grass and pavement, up and down.
// The starter player's layers (CharacterIk with the stair gait on, as PlayerBody runs it) over the UAL walk and jog.
#include "khy/AnimPlayer.h"
#include "khy/AnimRig.h"
#include "khy/CharacterIk.h"
#include "khy/MotionLimits.h"
#include "khy/Parse.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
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

float angleAt(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c) {
    const glm::vec3 u = glm::normalize(a - b), v = glm::normalize(c - b);
    return glm::degrees(std::acos(glm::clamp(glm::dot(u, v), -1.0f, 1.0f)));
}

struct Kerb {
    // Balance (Kees 2026-11-23: "both legs not on the ground means no balance"; "you try to keep your optimal height"):
    float lowest = 1e9f;        // m the hips were over the ground under the supporting foot (the lower of two) at the lowest
    int bothForward = 0;        // frames with both ankles over 12 cm ahead of the hips along the walk
    float kick = 0.0f;          // m a foot was over its ground at the most (a leg kicked out)
    int bothUp = 0;             // frames under a run's pace with neither foot down
    float worstStretch = 0.0f;  // the most a leg was stretched, hip to ankle over its length
    float hipsDropSpeed = 0.0f; // m/s the hips went down fastest (over the body's own fall)
    float kneeMin = 180.0f;     // degrees, the most bent knee of a standing leg
    uint64_t twitch = 0;        // frames past the twitch limits
};

// The kerb: `height` m (up; negative: down) at z = 2 along the walk. `still`: standing still `still` seconds just
// before the kerb first (at z = 1.7), then off at once (the run start after the kerb, Kees's screenshots).
Kerb walkKerb(float height, float speedWanted, bool stairGait, float still = 0.0f) {
    khy::AnimationSet set(ual());
    khy::AnimPlayer player(set);
    const float strideWalk = khy::clipStrideSpeed(ual(), set, set.find("Walk_Loop"));
    const float strideJog = khy::clipStrideSpeed(ual(), set, set.find("Jog_Fwd_Loop"));
    khy::AnimState* move = player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", 1.6f }, { "Jog_Fwd_Loop", 3.6f } });
    khy::AnimPlay now;
    now.fade = 0.0f;
    player.play(*move, now);
    khy::CharacterIk ik(ual(), &ual());
    ik.settings().tall.on = true;
    ik.settings().feet.soleSnap = 0.03f;
    ik.settings().tall.height = khy::computeRestPose(ual())[size_t(bone("pelvis"))][3].y;
    ik.settings().stairs.on = stairGait;
    khy::TwitchMeter twitch(ual());
    const glm::vec3 fwd = khy::modelForward(ual());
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
    const std::vector<glm::mat4> rest = khy::computeRestPose(ual());
    float leg = 0.0f;
    for (int i = 0; i < 2; ++i)
        leg += 0.5f * (glm::length(glm::vec3(rest[size_t(thigh[i])][3] - rest[size_t(calf[i])][3])) +
                       glm::length(glm::vec3(rest[size_t(calf[i])][3] - rest[size_t(ankle[i])][3])));
    Kerb k;
    glm::vec3 pos(0.0f, 0.0f, still > 0.0f ? 1.7f : 1.0f - 1.5f * speedWanted); // a second and a bit of the walk before the measured stretch
    float speed = 0.0f, drawnY = 0.0f, lastPelvis = 0.0f, lastDrawn = 0.0f;
    bool first = true;
    for (int f = 0; f < 60 * 4 + int(still * 60.0f); ++f) {
        speed = f < int(still * 60.0f) ? 0.0f : std::min(speedWanted, speed + 16.0f * dt);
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
        khy::Pose p = player.pose();
        const khy::Pose clip = p;
        ik.apply(ual(), p, toWorld, query, glm::vec3(0, 0, speed), dt);
        twitch.feed(ual(), clip, p, dt, toWorld);
        if ((still <= 0.0f && f < 60) || pos.z < 0.8f || pos.z > 3.4f) { // (a second in: the walk at its pace)
            first = true;
            continue;
        }
        const std::vector<glm::mat4> m = khy::poseToModel(ual(), p);
        const float pelvisY = (toWorld * m[size_t(pelvis)][3]).y;
        // Over the body's own move (the capsule stepping down follows the ground on its own).
        if (!first) k.hipsDropSpeed = std::max(k.hipsDropSpeed, ((lastPelvis - pelvisY) - (lastDrawn - drawnY)) / dt);
        first = false;
        lastPelvis = pelvisY;
        lastDrawn = drawnY;
        // The ground the hips stand over: the one standing foot's; with both down (the step's
        // double support), the lower one's (no hips stand taller than the lower leg reaches).
        float support = 1e9f;
        int ahead = 0, down = 0;
        const glm::vec3 pel(toWorld * m[size_t(pelvis)][3]);
        for (int i = 0; i < 2; ++i) {
            const glm::vec3 h(toWorld * m[size_t(thigh[i])][3]), kn(toWorld * m[size_t(calf[i])][3]), a(toWorld * m[size_t(ankle[i])][3]);
            k.worstStretch = std::max(k.worstStretch, glm::length(h - a) / leg);
            const bool isDown = ik.footDown(khy::CharacterIk::Side(i));
            if (isDown) {
                k.kneeMin = std::min(k.kneeMin, angleAt(h, kn, a));
                support = std::min(support, groundY(a.z));
                ++down;
            }
            if (a.z - pel.z > 0.12f) ++ahead;
            k.kick = std::max(k.kick, a.y - groundY(a.z));
        }
        if (support < 1e8f) k.lowest = std::min(k.lowest, pel.y - support);
        if (ahead == 2) ++k.bothForward;
        if (std::getenv("KHY_KERB_DUMP")) {
            const glm::vec3 a0(toWorld * m[size_t(ankle[0])][3]), a1(toWorld * m[size_t(ankle[1])][3]);
            const std::vector<glm::mat4> mc = khy::poseToModel(ual(), clip);
            const glm::vec3 c0(toWorld * mc[size_t(ankle[0])][3]), c1(toWorld * mc[size_t(ankle[1])][3]), cp(toWorld * mc[size_t(pelvis)][3]);
            std::printf("f%d v %.2f pelvis y %.3f | L%s %+.2f %.2f (clip %+.2f %.2f) R%s %+.2f %.2f (clip %+.2f %.2f) lockL %d lockR %d stair %.2f low %.3f gz %.2f tall %+.3f dY %.3f\n", f, double(speed), double(pel.y),
                        ik.footDown(khy::CharacterIk::Left) ? "*" : " ", double(a0.z - pel.z), double(a0.y), double(c0.z - cp.z), double(c0.y), ik.footDown(khy::CharacterIk::Right) ? "*" : " ",
                        double(a1.z - pel.z), double(a1.y), double(c1.z - cp.z), double(c1.y), int(ik.footLocked(khy::CharacterIk::Left)), int(ik.footLocked(khy::CharacterIk::Right)),
                        double(ik.stairGait().weight()), double(support < 1e8f ? pel.y - support : 9.0f), double(pel.z), double(ik.tallRaise()), double(drawnY));
        }
        if (down == 0 && speed < 2.5f) ++k.bothUp;
    }
    k.twitch = twitch.framesOver();
    return k;
}

void print(const char* name, const Kerb& k) {
    std::printf("[ kerb ] %-28s leg stretched to %.3f of its length at worst, hips down at %.2f m/s at worst, standing knee %.0f deg at most bent, %llu twitch frames; "
                "hips %.3f m over the supporting foot's ground at the lowest, %d frames both feet ahead, feet up to %.2f m, %d frames no foot down at a walk\n",
                name, double(k.worstStretch), double(k.hipsDropSpeed), double(k.kneeMin), static_cast<unsigned long long>(k.twitch), double(k.lowest),
                k.bothForward, double(k.kick), k.bothUp);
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
            const Kerb k = walkKerb(h, v, !std::getenv("KHY_KERB_NOSTAIR"));
            print(name, k);
            const Kerb& flat = v < 2.0f ? flatWalk : flatJog;
            if (std::getenv("KHY_KERB_REPORT")) continue;
            // Bug 218-34: no leg stretched past the flat walk's (straight is 1.0), the hips no faster down than
            // on flat ground and a step's drop, the standing knee as straight, no more twitches.
            EXPECT_LT(k.worstStretch, std::max(flat.worstStretch + 0.02f, 1.0f)) << name;
            EXPECT_LT(k.hipsDropSpeed, flat.hipsDropSpeed + 0.4f) << name;
            // (A leg stepping onto or off a 10 cm step bends as much as a person's does: 25 degrees more.)
            EXPECT_GT(k.kneeMin, flat.kneeMin - (std::abs(h) > 0.07f ? 25.0f : 15.0f)) << name;
            // (4 at a kerb: the balance rules took the flat walk from 10 twitch frames to 8, the kerb's stayed 12.)
            // (P2, Kees chose the smoother walk 2026-11-26: the kerb's budget is 5 at 5 cm; the flat walk lost 6 twitch frames, the kerb 5.)
            EXPECT_LE(k.twitch, flat.twitch + (std::abs(h) > 0.07f ? 5u : 5u)) << name;
            // Balance (Kees): the hips at their height over the supporting foot (a cm or two of the step's give, no
            // crouch), never both feet ahead of the hips, no foot kicked up past the flat walk's, a walk always on a foot.
            // A 10 cm step is a stair's riser more than a kerb: the hips over the lower foot in the double
            // support up to 7 cm lower (the rear leg reaches no further), the swing foot higher by the step it clears.
            EXPECT_GT(k.lowest, flat.lowest - (std::abs(h) > 0.07f ? 0.07f : 0.0205f)) << name;
            EXPECT_EQ(k.bothForward, 0) << name;
            EXPECT_LT(k.kick, flat.kick + 0.05f + std::max(0.0f, h) * 0.5f) << name;
            EXPECT_EQ(k.bothUp, 0) << name;
        }
}

// Kees's screenshots (2026-11-23): standing at the kerb, then off at a run: one leg kicked straight out at hip height,
// both feet in the air in a crouch. The start must be as balanced as a start on flat ground.
TEST(KerbGait, ARunStartAtTheKerbKeepsItsBalance) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    const Kerb flat = walkKerb(0.0f, 3.6f, true, 1.0f);
    print("flat, standing then jog", flat);
    if (!std::getenv("KHY_KERB_REPORT")) {
        EXPECT_EQ(flat.bothForward, 0);
        EXPECT_EQ(flat.bothUp, 0);
    }
    for (float h : { 0.05f, -0.05f }) {
        char name[64];
        std::snprintf(name, sizeof(name), "kerb %+.0f cm, standing then jog", double(h * 100.0f));
        const Kerb k = walkKerb(h, 3.6f, !std::getenv("KHY_KERB_NOSTAIR"), 1.0f);
        print(name, k);
        if (std::getenv("KHY_KERB_REPORT")) continue;
        EXPECT_EQ(k.bothForward, 0) << name;
        EXPECT_EQ(k.bothUp, 0) << name;
        EXPECT_LT(k.kick, flat.kick + 0.05f) << name;
        EXPECT_GT(k.lowest, flat.lowest - 0.02f) << name;
        EXPECT_LT(k.worstStretch, std::max(flat.worstStretch + 0.02f, 1.0f)) << name;
    }
}
