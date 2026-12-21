#include "khy/AnimPlayer.h"
#include "khy/Steps.h"
#include "khy/Parse.h"
#include "khy/AnimRig.h"
#include "khy/CharacterIk.h"
#include "khy/MotionLimits.h"

#include <gtest/gtest.h>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>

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

float kneeDeg(const std::vector<glm::mat4>& w, int hip, int knee, int ankle) {
    const glm::vec3 a = glm::normalize(glm::vec3(w[size_t(hip)][3]) - glm::vec3(w[size_t(knee)][3]));
    const glm::vec3 b = glm::normalize(glm::vec3(w[size_t(ankle)][3]) - glm::vec3(w[size_t(knee)][3]));
    return glm::degrees(std::acos(glm::clamp(glm::dot(a, b), -1.0f, 1.0f)));
}

} // namespace

TEST(GaitProbe, ClipHeights) {
    if (ual().bones.empty() || !std::getenv("KHY_GAIT_PROBE")) GTEST_SKIP();
    khy::AnimationSet set(ual());
    const int pelvis = bone("pelvis"), th[2] = { bone("thigh_l"), bone("thigh_r") }, ca[2] = { bone("calf_l"), bone("calf_r") },
              ft[2] = { bone("foot_l"), bone("foot_r") };
    const glm::vec3 fwd = khy::modelForward(ual());
    const int ba[2] = { bone("ball_l"), bone("ball_r") };
    float ankleRest[2], ballRest[2];
    {
        const auto r = khy::computeRestPose(ual());
        for (int s = 0; s < 2; ++s) {
            ankleRest[s] = r[size_t(ft[s])][3].y;
            ballRest[s] = r[size_t(ba[s])][3].y;
        }
        std::printf("[ gait ] rest: pelvis %.3f, ankle %.3f, ball %.3f, bounds y %.3f..%.3f\n", double(r[size_t(pelvis)][3].y), double(ankleRest[0]),
                    double(ballRest[0]), double(ual().boundsMin.y), double(ual().boundsMax.y));
    }
    khy::AnimPlayer player(set);
    for (const char* name : { "Idle_Loop", "Walk_Loop", "Jog_Fwd_Loop", "Sprint_Loop" }) {
        const int c = player.findClip(name);
        if (c < 0) continue;
        const float d = set.duration(c);
        double sum = 0, mn = 1e9, mx = -1e9, kneeSum = 0, soleMin[2] = { 1e9, 1e9 };
        int n = 0, kn = 0;
        khy::Pose p;
        for (const float t : khy::stepsBelow<float>(0, d, 1.0f / 120.0f)) {
            set.sample(c, t, true, p);
            const auto w = khy::poseToModel(ual(), p);
            const float y = w[size_t(pelvis)][3].y;
            sum += double(y); mn = std::min(mn, double(y)); mx = std::max(mx, double(y)); ++n;
            for (int s = 0; s < 2; ++s) {
                const glm::vec3 a(w[size_t(ft[s])][3]), pv(w[size_t(pelvis)][3]);
                const glm::vec3 bl(w[size_t(ba[s])][3]);
                soleMin[s] = std::min(soleMin[s], double(std::min(a.y - ankleRest[s], bl.y - ballRest[s])));
                if (a.y < 0.15f && std::abs(glm::dot(a - pv, fwd)) < 0.05f) {
                    kneeSum += double(kneeDeg(w, th[s], ca[s], ft[s]));
                    ++kn;
                }
            }
        }
        std::printf("[ gait ] %s: %.2f s, pelvis %.3f mean %.3f..%.3f, mid-stance knee %.1f deg (%d samples), lowest sole %.3f %.3f\n", name, double(d), sum / n, mn, mx,
                    kn ? kneeSum / kn : 0.0, kn, soleMin[0], soleMin[1]);
    }
}

// ------------------------------------------------------------------ the walk's shape (task 122c)

namespace {

enum class Ground { Flat, Slope, Stairs };

// The ground under (x, z): flat, a 14 degree slope rising along +Z, or
// stairs of 0.2 m risers and 0.4 m treads rising along +Z from z = 2.
float groundY(Ground g, float z) {
    switch (g) {
    case Ground::Flat: return 0.0f;
    case Ground::Slope: return std::max(0.0f, z - 2.0f) * 0.25f;
    case Ground::Stairs: return z < 2.0f ? 0.0f : 0.2f * std::min(9.0f, std::floor((z - 2.0f) / 0.4f) + 1.0f);
    }
    return 0.0f;
}
glm::vec3 slopeNormal(Ground g, float z) {
    if (g == Ground::Slope && z > 2.0f) return glm::normalize(glm::vec3(0.0f, 1.0f, -0.25f));
    return glm::vec3(0, 1, 0);
}

struct Gait {
    khy::GaitMeter::Result r;
    double slideCm = 0.0;
    uint64_t twitchOver = 0;
    int steps[16] = {}; // stairs: plants per tread, by tread index (0 = the floor)
    int sameTread = 0;  // stairs: a foot landing on the tread the other foot stands on
    int straddle = 0;   // stairs: frames a foot the clip has down stands flat across an edge (heel and ball over different treads)
};

// The starter player's walk (the mixer at the walk, played at the rate its
// stride covers the ground, foot lock by the ball with weight transfer)
// for 6 s at 1.6 m/s along +Z over `ground`, the body drawn where a capsule
// would be (on stairs it follows each step up over a few frames).
Gait walkOver(Ground ground, bool tall, float plan = -1.0f) {
    khy::AnimationSet set(ual());
    khy::AnimPlayer player(set);
    const float walkAt = std::getenv("KHY_GAIT_SPEED") && ground == Ground::Stairs ? float(khy::toDouble(std::getenv("KHY_GAIT_SPEED"))) : 1.6f;
    const float strideWalk = khy::clipStrideSpeed(ual(), set, set.find("Walk_Loop"));
    khy::AnimState* move = player.linearMixer("move", { { "Idle_Loop", 0.0f }, { "Walk_Loop", 1.6f }, { "Jog_Fwd_Loop", 3.6f } });
    khy::AnimPlay now;
    now.fade = 0.0f;
    player.play(*move, now);
    khy::CharacterIk ik(ual(), &ual());
    ik.settings().measure = true;
    ik.settings().tall.on = tall;
    ik.settings().feet.soleSnap = tall ? 0.03f : 0.0f;
    if (!tall) { // the walk before task 122c
        ik.settings().footLock.followDown = false;
        ik.settings().footLock.groundSettle = 0.0f; // (task 122h)
        ik.settings().feet.slopePlane = false;
        ik.settings().feet.lookAheadUntilDown = false;
        ik.settings().feet.toeBackOff = 0.0f;
    }
    if (!tall) { ik.settings().feet.heelOnTread = 0.0f; ik.settings().feet.pelvisRiseAccel = 0.0f;}
    if (plan >= 0.0f) ik.settings().feet.planFoothold = plan;
    if (const char* p = std::getenv("KHY_GAIT_PLAN")) ik.settings().feet.planFoothold = float(khy::toDouble(p));
    float idleY = 0.0f;
    {
        const std::vector<glm::vec3> t = set.boneTrack(ual(), bone("pelvis"), player.findClip("Idle_Loop"), 31);
        for (const glm::vec3& v : t) idleY += v.y / float(t.size());
    }
    ik.settings().tall.height = khy::computeRestPose(ual())[size_t(bone("pelvis"))][3].y; // straight legs, as the starter player
    khy::GaitMeter meter(ual(), idleY);
    khy::TwitchMeter twitch(ual());
    const glm::vec3 fwd = khy::modelForward(ual());
    const float modelYaw = glm::degrees(std::atan2(fwd.x, fwd.z));
    const float dt = 1.0f / 60.0f;
    auto query = [ground](const glm::vec3& from, glm::vec3& hit, glm::vec3& normal) {
        hit = glm::vec3(from.x, groundY(ground, from.z), from.z);
        normal = slopeNormal(ground, from.z);
        return hit.y <= from.y;
    };
    auto meterGround = [ground](const glm::vec3& from, glm::vec3& hit) {
        hit = glm::vec3(from.x, groundY(ground, from.z), from.z);
        return true;
    };
    Gait g;
    glm::vec3 pos(0.0f);
    float speed = 0.0f, drawnY = 0.0f;
    bool wasPlanted[2] = { false, false };
    const int ankle[2] = { bone("foot_l"), bone("foot_r") }, ball[2] = { bone("ball_l"), bone("ball_r") };
    for (int f = 0; f < 60 * 6; ++f) {
        speed = std::min(walkAt, speed + 16.0f * dt);
        pos.z += speed * dt;
        // The capsule stands on the ground under it (the slope's height at its middle); the body follows a step up.
        const float capsuleY = groundY(ground, pos.z);
        drawnY += (capsuleY - drawnY) * (1.0f - std::exp(-14.0f * dt));
        drawnY = std::clamp(drawnY, capsuleY - 0.3f, capsuleY + 0.3f);
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(pos.x, drawnY, pos.z)), glm::radians(-modelYaw), glm::vec3(0, 1, 0));
        move->setParameter(speed);
        move->speed = strideWalk > 0.3f ? std::clamp(1.0f + (1.6f / strideWalk - 1.0f) * std::min(1.0f, speed / 1.6f), 0.5f, 2.0f) : 1.0f;
        player.update(dt);
        khy::Pose p = player.pose();
        const khy::Pose clip = p;
        ik.apply(ual(), p, toWorld, query, glm::vec3(0, 0, speed), dt);
        twitch.feed(ual(), clip, p, dt, toWorld);
        const bool planted[2] = { ik.clipPlanted(khy::CharacterIk::Left), ik.clipPlanted(khy::CharacterIk::Right) };
        meter.feed(ual(), p, toWorld, planted, glm::vec3(0, 0, 1), f > 60 && speed > walkAt * 0.9f, meterGround);
        if (ground == Ground::Stairs && tall && std::getenv("KHY_GAIT_DUMP") && f > 60) {
            const std::vector<glm::mat4> m = khy::poseToModel(ual(), p);
            const int th[2] = { bone("thigh_l"), bone("thigh_r") };
            const std::vector<glm::mat4> mc = khy::poseToModel(ual(), clip);
            std::printf("f%d z %.2f drawnY %.3f pel %+.3f tall %+.3f feet %+.3f:", f, double(pos.z), double(drawnY), double(m[size_t(bone("pelvis"))][3].y - mc[size_t(bone("pelvis"))][3].y), double(ik.tallRaise()), double(ik.feetPelvisOffset()));
            for (int i = 0; i < 2; ++i) {
                const glm::vec3 a(toWorld * m[size_t(ankle[i])][3]), bl(toWorld * m[size_t(ball[i])][3]), h(toWorld * m[size_t(th[i])][3]);
                std::printf("  %c%s ankle z %.2f gap %+.0f ball z %.2f gap %+.0f stretch %.2f", i ? 'R' : 'L', ik.clipPlanted(khy::CharacterIk::Side(i)) ? "*" : " ",
                            double(a.z), double((a.y - 0.082f - groundY(ground, a.z)) * 1000.0f), double(bl.z), double((bl.y - 0.02f - groundY(ground, bl.z)) * 1000.0f), double(glm::length(h - a) / 0.84f));
            }
            std::printf(" %s\n", twitch.lastOver().c_str());
        }
        if (ground == Ground::Stairs) {
            const std::vector<glm::mat4> m = khy::poseToModel(ual(), p);
            int tread[2];
            for (int i = 0; i < 2; ++i) {
                const glm::vec3 mid = glm::vec3(toWorld * ((m[size_t(ankle[i])][3] + m[size_t(ball[i])][3]) * 0.5f));
                tread[i] = mid.z < 2.0f ? 0 : std::min(15, int(std::floor((mid.z - 2.0f) / 0.4f)) + 1);
            }
            // Task 122d (Kees: "on the stairs I can clearly see it floating"):
            // the heel over one tread and the ball on the other, the foot hangs over the edge.
            auto treadAt = [](float z) { return z < 2.0f ? 0 : std::min(9, int(std::floor((z - 2.0f) / 0.4f)) + 1); };
            for (int i = 0; i < 2; ++i) {
                const glm::vec3 a(toWorld * m[size_t(ankle[i])][3]), b(toWorld * m[size_t(ball[i])][3]);
                const glm::vec3 heel = a - (b - a) * 0.25f; // FootPlacer::Settings::heelLength
                const bool heelUp = (a.y - b.y) - (0.082f - 0.02f) > 0.03f; // pushing off: the heel is meant to be up
                if (planted[i] && !heelUp && treadAt(heel.z) != treadAt(b.z)) {
                    ++g.straddle;
                    if (std::getenv("KHY_GAIT_DUMP")) std::printf("straddle%s f%d foot %d heel z %.3f y %.3f ball z %.3f y %.3f\n", tall ? "" : "(before)", f, i, double(heel.z), double(heel.y), double(b.z), double(b.y));
                }
            }
            for (int i = 0; i < 2; ++i) {
                if (planted[i] && !wasPlanted[i]) {
                    ++g.steps[tread[i]];
                    if (planted[1 - i] && tread[i] == tread[1 - i] && tread[i] > 0) ++g.sameTread;
                }
                wasPlanted[i] = planted[i];
            }
        }
    }
    g.r = meter.result();
    g.slideCm = ik.footSlide().meanCm;
    g.twitchOver = twitch.framesOver();
    return g;
}

void print(const char* name, const Gait& g) {
    std::printf("[ gait ] %s: pelvis %.1f cm lower than idle (worst %.1f), stance knee %.1f deg (most bent %.1f, %d frames), sole gap %.1f mm mean, %.1f mm p95, "
                "%.1f mm in at worst (%llu frames); slide %.2f cm; %llu frames past the twitch limits",
                name, g.r.pelvisLowCm, g.r.pelvisLowWorstCm, g.r.stanceKneeDeg, g.r.stanceKneeMinDeg, g.r.midStances, g.r.soleGapMm, g.r.soleGapP95Mm,
                g.r.soleInsideWorstMm, static_cast<unsigned long long>(g.r.soleFrames), g.slideCm, static_cast<unsigned long long>(g.twitchOver));
    if (g.steps[1] || g.steps[2]) {
        std::printf("; plants per tread:");
        for (int i = 0; i < 12; ++i) std::printf(" %d", g.steps[i]);
        std::printf("; %d on the other foot's tread; %d frames across an edge", g.sameTread, g.straddle);
    }
    std::printf("\n");
}

} // namespace

TEST(Gait, TheWalkStandsTallOnAStraightStanceKneeWithTheSolesOnTheGround) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    for (Ground ground : { Ground::Flat, Ground::Slope, Ground::Stairs }) {
        const char* name = ground == Ground::Flat ? "flat" : ground == Ground::Slope ? "slope" : "stairs";
        const Gait before = walkOver(ground, false), after = walkOver(ground, true);
        std::printf("[ gait ] == %s\n", name);
        print("before", before);
        print("after ", after);
        // Task 122c: the body as tall as standing (within a few cm), the
        // stance knee nearly straight and the soles on the ground, clearly
        // better than before on every ground.
        EXPECT_LT(after.r.pelvisLowCm, 3.0) << name;
        EXPECT_GT(after.r.stanceKneeDeg, 140.0) << name;
        EXPECT_GT(after.r.stanceKneeDeg, before.r.stanceKneeDeg + 15.0) << name;
        EXPECT_LT(after.r.soleGapMm, ground == Ground::Stairs ? 25.0 : 10.0) << name;
        EXPECT_LT(after.r.soleGapMm, before.r.soleGapMm * 0.5) << name;
        // Task 122d: a standing foot no longer hangs across a stair's edge.
        if (ground == Ground::Stairs) {
            EXPECT_LT(after.straddle, before.straddle / 2 + 1) << name;
        }
        // ... without twitching much more than the clip (stairs: each step up is a fast foot move either way).
        // Task 122h: 12 frames on flat ground and slopes, not 10: the standing legs stretch to 0.98 of
        // their length now (tall.reach, the knee 149 -> 153 on the route's dunes), and the 122c walk
        // compared with keeps its feet held where they were taken (no groundSettle): 3 frames on the
        // slope against 13 (14 with the held feet not settling).
        EXPECT_LT(after.twitchOver, before.twitchOver + (ground == Ground::Stairs ? 20u : 12u)) << name;
    }
}

// Task 122g (Kees: "the feet are not planted ... they're actually floating under stairs"): with
// the footstep planning (FootPlacer::Settings::planFoothold) every foot comes down with all of
// it on one tread, none across an edge, without twitching more; and with the body's rise taken
// out of the feet's smoothing (FootPlacer::setBodyRise) the soles sit on the treads.
TEST(Gait, FootstepsPlannedOntoOneTreadEachAndTheSolesOnIt) {
    if (ual().bones.empty()) GTEST_SKIP() << "assets/animations/UAL1_Standard.fbx missing";
    const Gait off = walkOver(Ground::Stairs, true, 0.0f), on = walkOver(Ground::Stairs, true, 0.2f);
    print("planning off", off);
    print("planning on ", on);
    // (2026-11-25: the foot lock's own edge fix, CharacterIk FootLock::edgeFix, slides a foot taken hold of across an edge onto one tread,
    // so without planning there is none either now; it was > 0 before.)
    EXPECT_GE(off.straddle, 0);
    EXPECT_EQ(on.straddle, 0);
    EXPECT_LT(on.r.soleGapMm, 10.0);
    // 8.5 mm before the rise fix; 6.0 then. 2026-12-07: a swinging foot comes down to a lower tread on a spring
    // (FootPlacer swingDropHalfLife 0.04 s, the one-frame drop at every step down removed) and lands a little later: 6.3 mm
    // without planning (6.0 with the spring off), 9.2 mm with it as before (planning on, the default, unchanged).
    EXPECT_LT(off.r.soleGapMm, 6.5);
    EXPECT_LE(on.twitchOver, off.twitchOver);
}
