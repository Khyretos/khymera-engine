// The starter player's crawl on hands and knees (games/template/animation/PlayerCrawl.h,
// task 122d): through a low cave the body stays out of the ceiling and the
// walls, the hands and knees are on the floor, and a limb on the floor does
// not slide. On the engine's own mannequin and its crouch walk
// (assets/animations/UAL1_Standard.fbx, in the repository), against a
// made-up cave seen through the ray function.

#include "TimingBudget.h"
#include "PlayerCrawl.h"

#include "khy/AnimRig.h"
#include "khy/Animator.h"
#include "khy/BodyShape.h"
#include "khy/ModelAsset.h"
#include "khy/PosePops.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>

namespace {

using starter::Crawl;

struct Body {
    khy::ModelData rig;
    std::unique_ptr<khy::AnimationSet> set;
    std::unique_ptr<khy::Animator> anim;
    khy::BodyShape shape;
    float yaw = 0.0f;
    bool ok = false;
};

Body& mannequin() {
    static Body b = [] {
        Body m;
        const std::filesystem::path f = std::filesystem::path(KHY_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
        if (!std::filesystem::exists(f)) return m;
        m.rig = khy::loadModel(f.string());
        m.set = std::make_unique<khy::AnimationSet>(m.rig);
        m.anim = std::make_unique<khy::Animator>(*m.set);
        int clip = m.set->find("Crouch_Fwd_Loop");
        if (clip < 0) clip = m.set->find("Walk_Loop");
        if (clip >= 0) m.anim->play(m.anim->addClipState("crouch", clip), 0.0f);
        m.shape = khy::BodyShape::fit(m.rig);
        // Facing -Z (the way PlayerBody turns it).
        const glm::vec3 fwd = khy::modelForward(m.rig);
        m.yaw = 180.0f - glm::degrees(std::atan2(fwd.x, fwd.z));
        m.ok = !m.rig.bones.empty();
        return m;
    }();
    return b;
}

int boneOf(const khy::ModelData& rig, const char* canonical) {
    for (size_t i = 0; i < rig.bones.size(); ++i)
        if (khy::canonicalBoneName(rig.bones[i].name) == canonical) return static_cast<int>(i);
    return -1;
}

// A cave along -Z: floor at y = 0, ceiling at `height`, walls at x = +-width/2. `solidFloor`:
// a ray from under the floor hits its underside the way the physics' boxes do (task 122e).
Crawl::RayQuery cave(float height, float width, bool solidFloor = false) {
    return [height, width, solidFloor](const glm::vec3& from, const glm::vec3& dir, float length) {
        Crawl::Ray r;
        auto hitAt = [&](float d, const glm::vec3& n) {
            if (d >= 0.0f && d <= length && (!r.hit || d < r.distance)) {
                r.hit = true;
                r.distance = d;
                r.point = from + dir * d;
                r.normal = n;
            }
        };
        if (dir.y < -1e-4f) hitAt(from.y / -dir.y, glm::vec3(0, 1, 0));
        if (dir.y > 1e-4f && height > 0.0f) hitAt((height - from.y) / dir.y, glm::vec3(0, -1, 0));
        if (solidFloor && dir.y > 1e-4f && from.y < 0.0f) hitAt(-from.y / dir.y, glm::vec3(0, -1, 0));
        if (width > 0.0f && std::abs(dir.x) > 1e-4f) {
            const float face = dir.x > 0.0f ? width * 0.5f : -width * 0.5f;
            hitAt((face - from.x) / dir.x, glm::vec3(-glm::sign(dir.x), 0, 0));
        }
        return r;
    };
}

struct CrawlRun {
    float worstClear = 1.0f;     // m, the body against the ceiling and walls (< 0 inside)
    float worstFloor = 1.0f;     // m, the lowest joint over the floor
    float worstSlide = 0.0f;     // m a hand or knee on the floor moved in one frame, at most
    float handOnFloor = 0.0f;    // m, the highest a hand on the floor was over it
    float hips = 0.0f;           // m, the pelvis over the floor at the end
    float trunkPitch = 0.0f;     // degrees the trunk is from level at the end (+ shoulders higher)
    int minDown = 4;
    std::string lowest;          // the bone that went lowest
    int slideLimb = -1;          // which slid most (left hand, right hand, left knee, right knee)
};

// `flat` 1: flat on the belly (G120 part 2, Crawl::setFlat); measured once it is all the way down.
CrawlRun crawl(float height, float width, float speed, float seconds, float xOffset = 0.0f, float flat = 0.0f) {
    Body& b = mannequin();
    Crawl c(b.rig);
    c.setFlat(flat);
    const Crawl::RayQuery ray = cave(height, width);
    const int pelvis = boneOf(b.rig, "pelvis"), chestL = boneOf(b.rig, "upperarm_l"), chestR = boneOf(b.rig, "upperarm_r");
    const int limbs[4] = { boneOf(b.rig, "hand_l"), boneOf(b.rig, "hand_r"), boneOf(b.rig, "calf_l"), boneOf(b.rig, "calf_r") };
    CrawlRun out;
    glm::vec3 last[4]{};
    bool wasDown[4] = { false, false, false, false };
    const float dt = 1.0f / 60.0f;
    const int frames = static_cast<int>(seconds * 60.0f);
    for (int i = 0; i < frames; ++i) {
        b.anim->update(dt);
        khy::Pose pose = b.anim->pose();
        const glm::vec3 at(xOffset, 0.0f, -speed * dt * static_cast<float>(i));
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), at), glm::radians(b.yaw), glm::vec3(0, 1, 0));
        c.apply(b.rig, pose, toWorld, glm::vec3(0, 0, -1), speed, 1.0f, b.shape, ray, dt);
        if (c.state().weight < 0.98f || (flat > 0.0f && c.state().flat < 0.98f)) continue; // fading in
        const std::vector<glm::mat4> w = khy::poseToModel(b.rig, pose);
        out.worstClear = std::min(out.worstClear, c.clearance(b.rig, pose, toWorld, b.shape, ray));
        for (size_t k = 0; k < w.size(); ++k) {
            const float y = glm::vec3(toWorld * w[k][3]).y;
            if (y < out.worstFloor) {
                out.worstFloor = y;
                out.lowest = b.rig.bones[k].name;
            }
        }
        for (int l = 0; l < 4; ++l) {
            const glm::vec3 p(toWorld * w[static_cast<size_t>(limbs[l])][3]);
            const bool down = c.state().limbDown[l];
            if (down && wasDown[l]) {
                const float slide = glm::length(glm::vec3(p.x - last[l].x, 0.0f, p.z - last[l].z));
                if (slide > out.worstSlide) {
                    out.worstSlide = slide;
                    out.slideLimb = l;
                }
            }
            if (down && l < 2) out.handOnFloor = std::max(out.handOnFloor, p.y);
            wasDown[l] = down;
            last[l] = p;
        }
        out.minDown = std::min(out.minDown, c.state().down);
        if (std::getenv("KHY_CRAWL_DUMP") && i % 10 == 0) {
            std::printf("f%d down %d phase %.2f drop %.3f:", i, c.state().down, double(c.state().phase), double(c.state().lowered));
            for (const char* n : { "pelvis", "spine_03", "neck_01", "head", "upperarm_l", "hand_l", "hand_r", "thigh_l", "calf_l", "foot_l", "ball_l", "calf_r", "foot_r" }) {
                const int bi = boneOf(b.rig, n);
                if (bi < 0) continue;
                const glm::vec3 p(toWorld * w[static_cast<size_t>(bi)][3]);
                std::printf(" %s(%.2f %.2f %.2f)", n, double(p.x), double(p.y), double(p.z - at.z));
            }
            std::printf("\n");
        }
        const glm::vec3 hp(toWorld * w[static_cast<size_t>(pelvis)][3]);
        const glm::vec3 sp = (glm::vec3(toWorld * w[static_cast<size_t>(chestL)][3]) + glm::vec3(toWorld * w[static_cast<size_t>(chestR)][3])) * 0.5f;
        out.hips = hp.y;
        const glm::vec3 d = sp - hp;
        out.trunkPitch = glm::degrees(std::atan2(d.y, glm::length(glm::vec2(d.x, d.z))));
    }
    return out;
}

} // namespace

TEST(PlayerCrawl, FindsTheMannequinsBones) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    EXPECT_TRUE(Crawl(b.rig).valid());
    EXPECT_TRUE(b.shape.valid());
}

TEST(PlayerCrawl, OnHandsAndKneesTheTrunkLiesAboutLevel) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    const CrawlRun r = crawl(0.0f, 0.0f, 0.6f, 2.0f); // no ceiling, no walls
    EXPECT_GT(r.hips, 0.35f);
    EXPECT_LT(r.hips, 0.62f);
    EXPECT_GT(r.trunkPitch, -12.0f) << "the shoulders over the hands, not lower than the hips";
    EXPECT_LT(r.trunkPitch, 25.0f) << "the trunk lies about level";
    EXPECT_EQ(r.minDown, 3) << "three limbs on the floor at any time (one swings)";
}

TEST(PlayerCrawl, HandsAndKneesOnTheFloorDoNotSlide) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    const CrawlRun r = crawl(0.0f, 0.0f, 0.6f, 3.0f);
    EXPECT_LT(r.handOnFloor, 0.07f);
    EXPECT_LT(r.worstSlide, 0.004f) << "a limb on the floor moved " << r.worstSlide * 1000.0f << " mm in a frame (limb " << r.slideLimb << ")";
    EXPECT_GT(r.worstFloor, -0.01f) << "nothing goes into the floor (" << r.lowest << ")";
    std::printf("crawl: hips %.2f m, trunk %.1f deg, a limb on the floor moved %.2f mm a frame at most, the lowest bone %.1f mm over the floor\n",
                double(r.hips), double(r.trunkPitch), double(r.worstSlide * 1000.0f), double(r.worstFloor * 1000.0f));
}

TEST(PlayerCrawl, StaysOutOfALowCavesCeilingAndWalls) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    // The walk demo's crawl cave: 0.85 m high, 1.1 m wide; and a lower one the fit must go down for.
    const CrawlRun fits = crawl(0.85f, 1.1f, 0.6f, 3.0f);
    EXPECT_GT(fits.worstClear, -0.005f) << "the body is " << -fits.worstClear * 1000.0f << " mm inside the cave";
    const CrawlRun low = crawl(0.72f, 1.1f, 0.6f, 3.0f);
    EXPECT_GT(low.worstClear, -0.005f) << "0.72 m: the body is " << -low.worstClear * 1000.0f << " mm inside the cave";
    EXPECT_LT(low.hips, fits.hips) << "a lower ceiling: the hips go lower";
    // Crawling close to the left wall: the body moves away from it.
    const CrawlRun side = crawl(0.85f, 1.1f, 0.6f, 3.0f, -0.32f);
    EXPECT_GT(side.worstClear, -0.005f) << "near a wall: " << -side.worstClear * 1000.0f << " mm inside it";
    std::printf("crawl: closest to the roof or a wall %.1f mm (0.85 m cave), %.1f mm (0.72 m, hips %.2f m), %.1f mm (next to the wall)\n",
                double(fits.worstClear * 1000.0f), double(low.worstClear * 1000.0f), double(low.hips), double(side.worstClear * 1000.0f));
}

// Task 122e (the 122d PC run: 155 pose pops crawling, 62 crouching): getting down, crawling
// on the moving crouch walk and getting up again, no bone turns past PosePopDetector's limit
// (25 degrees in a frame at 60 fps), and no hand or knee twitches: TwitchMeter's rule, past
// 2.5 m/s and 60 m/s^2 in the same frame (a smooth swing may pass 2.5 m/s: a crawling knee
// swings at 2.4 m/s, 2.7 while getting up).
TEST(PlayerCrawl, NoPosePopsDownCrawlingAndUp) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    Crawl c(b.rig);
    const Crawl::RayQuery ray = cave(0.85f, 1.1f);
    khy::PosePopDetector pops;
    const int limbs[4] = { boneOf(b.rig, "hand_l"), boneOf(b.rig, "hand_r"), boneOf(b.rig, "calf_l"), boneOf(b.rig, "calf_r") };
    glm::vec3 last[4]{}, lastVel[4]{};
    float fastest = 0.0f, sharpest = 0.0f;
    int twitches = 0, twitchAt = -1;
    const float dt = 1.0f / 60.0f, speed = 0.42f;
    float z = 0.0f;
    for (int i = 0; i < 60 * 9; ++i) {
        const float want = i < 60 * 6 ? 1.0f : 0.0f; // down, crawl, then up
        b.anim->update(dt);
        khy::Pose pose = b.anim->pose();
        z -= speed * dt;
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, z)), glm::radians(b.yaw), glm::vec3(0, 1, 0));
        c.apply(b.rig, pose, toWorld, glm::vec3(0, 0, -1), speed, want, b.shape, ray, dt);
        pops.feed(pose, dt);
        const std::vector<glm::mat4> w = khy::poseToModel(b.rig, pose);
        for (int l = 0; l < 4; ++l) {
            const glm::vec3 p(toWorld * w[static_cast<size_t>(limbs[l])][3]);
            const glm::vec3 vel = (p - last[l]) / dt;
            // Only while the crawl writes bones: at weight 0 the crouch clip on its own is the clip's
            // business (its knee swings at 3.6 m/s against this test's slow 0.42 m/s travel).
            if (i > 1 && c.state().weight > 0.0f) {
                const float v = glm::length(vel), a = glm::length(vel - lastVel[l]) / dt;
                fastest = std::max(fastest, v);
                sharpest = std::max(sharpest, a);
                if (v > 2.5f && a > 60.0f && twitches++ == 0) twitchAt = i;
            }
            lastVel[l] = vel;
            last[l] = p;
        }
    }
    std::string first;
    if (!pops.pops().empty()) first = b.rig.bones[static_cast<size_t>(pops.pops().front().bone)].name + " at frame " + std::to_string(pops.pops().front().frame);
    EXPECT_EQ(pops.popCount(), 0u) << "first: " << first;
    EXPECT_EQ(twitches, 0) << "first at frame " << twitchAt;
    std::printf("crawl down, along and up: hands and knees at most %.2f m/s, %.1f m/s^2\n", double(fastest), double(sharpest));
}

// Task 122h (the 122g PC route: the pelvis, thighs and arms 31-49 degrees in one frame as the body
// stood up out of the crawl into a walk, and the crawl meter's 10.3 m/s): fading out, the weight
// passed under baseUntil again and the crawl's still frame was swapped for the live clip at once,
// half blended in. Here the live clip under the fade out is another pose (the rig at rest: up and
// walking on) than the one the crawl began over: no pops on the way up.
TEST(PlayerCrawl, StandingUpIntoAnotherClipDoesNotPop) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    Crawl c(b.rig);
    const Crawl::RayQuery ray = cave(0.85f, 1.1f);
    khy::PosePopDetector pops;
    const khy::Pose upright = khy::AnimationSet(b.rig).restPose();
    const float dt = 1.0f / 60.0f, speed = 0.42f;
    float z = 0.0f;
    for (int i = 0; i < 60 * 8; ++i) {
        const bool crawling = i < 60 * 5;
        b.anim->update(dt);
        khy::Pose pose = crawling ? b.anim->pose() : upright;
        z -= speed * dt;
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, z)), glm::radians(b.yaw), glm::vec3(0, 1, 0));
        c.apply(b.rig, pose, toWorld, glm::vec3(0, 0, -1), speed, crawling ? 1.0f : 0.0f, b.shape, ray, dt);
        // From the first frame of the fade out (the switch of clips under a full crawl is the
        // crawl's to hide; the test's clip change is instant, a mixer's would blend).
        if (i >= 60 * 5) pops.feed(pose, dt);
    }
    EXPECT_EQ(c.state().weight, 0.0f); // all the way up
    std::string first;
    if (!pops.pops().empty()) first = b.rig.bones[static_cast<size_t>(pops.pops().front().bone)].name + " at frame " + std::to_string(pops.pops().front().frame);
    EXPECT_EQ(pops.popCount(), 0u) << "first: " << first;
}

// Task 122e (the PC's 14 cm a step): a knee's capsule a little under a solid floor sees the
// floor's underside right over it. Taken for the cave's roof, the fit pressed the body down to
// its lowest and the knees rode along with it. A roof is above the floor: the same crawl.
TEST(PlayerCrawl, TheFloorIsNotARoof) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    Crawl c(b.rig);
    const Crawl::RayQuery ray = cave(0.85f, 1.1f, true);
    khy::Pose pose;
    glm::mat4 toWorld(1.0f);
    for (int i = 0; i < 120; ++i) {
        b.anim->update(1.0f / 60.0f);
        pose = b.anim->pose();
        toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -0.42f * static_cast<float>(i) / 60.0f)), glm::radians(b.yaw),
                              glm::vec3(0, 1, 0));
        c.apply(b.rig, pose, toWorld, glm::vec3(0, 0, -1), 0.42f, 1.0f, b.shape, ray, 1.0f / 60.0f);
    }
    EXPECT_LT(c.state().lowered, 0.01f);
    // The same body 6 cm into the floor (its knees and shins under it): no roof over it.
    float roof = 0.0f;
    c.clearance(b.rig, pose, glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, -0.06f, 0.0f)) * toWorld, b.shape, ray, &roof);
    EXPECT_EQ(roof, 0.0f) << "the floor's underside taken for a roof " << roof * 1000.0f << " mm into it";
}

TEST(PlayerCrawl, CostsLittle) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    Crawl c(b.rig);
    const Crawl::RayQuery ray = cave(0.85f, 1.1f);
    const glm::mat4 toWorld = glm::rotate(glm::mat4(1.0f), glm::radians(b.yaw), glm::vec3(0, 1, 0));
    b.anim->update(1.0f / 60.0f);
    const khy::Pose clip = b.anim->pose();
    for (int i = 0; i < 60; ++i) { // faded in
        khy::Pose p = clip;
        c.apply(b.rig, p, toWorld, glm::vec3(0, 0, -1), 0.6f, 1.0f, b.shape, ray, 1.0f / 60.0f);
    }
    const int frames = 300;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; ++i) {
        khy::Pose p = clip;
        c.apply(b.rig, p, toWorld, glm::vec3(0, 0, -1), 0.6f, 1.0f, b.shape, ray, 1.0f / 60.0f);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / frames;
    std::printf("crawl: %.3f ms a frame (the pose, the fit's rays and capsules)\n", ms);
    EXPECT_LT(ms, khy_test::timingLimitMs(2.0)) << "a debug or a slow machine may be slower; Release is far under this";
}

// G120 part 2: flat on the belly (the army crawl) the body lies under a roof 0.55 m up, where hands and knees (0.72 m at
// the lowest, above) cannot go: the hips on the floor, the trunk about level, a forearm and the opposite knee moving
// together, nothing in the floor or the roof.
TEST(PlayerCrawl, FlatOnTheBellyItGoesUnderAHalfMetreRoof) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    const CrawlRun knees = crawl(0.0f, 0.0f, 0.3f, 3.0f);
    const CrawlRun r = crawl(0.55f, 1.1f, 0.3f, 6.0f, 0.0f, 1.0f);
    EXPECT_LT(r.hips, 0.25f) << "the pelvis down on the floor";
    EXPECT_LT(r.hips, knees.hips - 0.15f) << "well under the hands-and-knees hips";
    EXPECT_GT(r.trunkPitch, -10.0f);
    EXPECT_LT(r.trunkPitch, 20.0f) << "the trunk lies about level";
    EXPECT_GE(r.minDown, 2) << "a forearm and the opposite knee swing together: two limbs down at least";
    EXPECT_GT(r.worstFloor, -0.02f) << "nothing goes into the floor (" << r.lowest << ")";
    EXPECT_GT(r.worstClear, -0.01f) << "the body is " << -r.worstClear * 1000.0f << " mm inside the 0.55 m roof";
    std::printf("flat crawl: hips %.2f m (hands and knees %.2f), trunk %.1f deg, closest to the roof %.1f mm, lowest bone %.1f mm (%s)\n",
                double(r.hips), double(knees.hips), double(r.trunkPitch), double(r.worstClear * 1000.0f), double(r.worstFloor * 1000.0f), r.lowest.c_str());
}
