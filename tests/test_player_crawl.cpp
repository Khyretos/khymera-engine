// The starter player's crawl on hands and knees (games/template/PlayerCrawl.h,
// task 122d): through a low cave the body stays out of the ceiling and the
// walls, the hands and knees are on the floor, and a limb on the floor does
// not slide. On the engine's own mannequin and its crouch walk
// (assets/animations/UAL1_Standard.fbx, in the repository), against a
// made-up cave seen through the ray function.

#include "PlayerCrawl.h"

#include "kke/AnimRig.h"
#include "kke/Animator.h"
#include "kke/BodyShape.h"
#include "kke/ModelAsset.h"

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
    kke::ModelData rig;
    std::unique_ptr<kke::AnimationSet> set;
    std::unique_ptr<kke::Animator> anim;
    kke::BodyShape shape;
    float yaw = 0.0f;
    bool ok = false;
};

Body& mannequin() {
    static Body b = [] {
        Body m;
        const std::filesystem::path f = std::filesystem::path(KKE_SOURCE_DIR) / "assets/animations/UAL1_Standard.fbx";
        if (!std::filesystem::exists(f)) return m;
        m.rig = kke::loadModel(f.string());
        m.set = std::make_unique<kke::AnimationSet>(m.rig);
        m.anim = std::make_unique<kke::Animator>(*m.set);
        int clip = m.set->find("Crouch_Fwd_Loop");
        if (clip < 0) clip = m.set->find("Walk_Loop");
        if (clip >= 0) m.anim->play(m.anim->addClipState("crouch", clip), 0.0f);
        m.shape = kke::BodyShape::fit(m.rig);
        // Facing -Z (the way PlayerBody turns it).
        const glm::vec3 fwd = kke::modelForward(m.rig);
        m.yaw = 180.0f - glm::degrees(std::atan2(fwd.x, fwd.z));
        m.ok = !m.rig.bones.empty();
        return m;
    }();
    return b;
}

int boneOf(const kke::ModelData& rig, const char* canonical) {
    for (size_t i = 0; i < rig.bones.size(); ++i)
        if (kke::canonicalBoneName(rig.bones[i].name) == canonical) return static_cast<int>(i);
    return -1;
}

// A cave along -Z: floor at y = 0, ceiling at `height`, walls at x = +-width/2.
Crawl::RayQuery cave(float height, float width) {
    return [height, width](const glm::vec3& from, const glm::vec3& dir, float length) {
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

CrawlRun crawl(float height, float width, float speed, float seconds, float xOffset = 0.0f) {
    Body& b = mannequin();
    Crawl c(b.rig);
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
        kke::Pose pose = b.anim->pose();
        const glm::vec3 at(xOffset, 0.0f, -speed * dt * static_cast<float>(i));
        const glm::mat4 toWorld = glm::rotate(glm::translate(glm::mat4(1.0f), at), glm::radians(b.yaw), glm::vec3(0, 1, 0));
        c.apply(b.rig, pose, toWorld, glm::vec3(0, 0, -1), speed, 1.0f, b.shape, ray, dt);
        if (c.state().weight < 0.98f) continue; // fading in
        const std::vector<glm::mat4> w = kke::poseToModel(b.rig, pose);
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
        if (std::getenv("KKE_CRAWL_DUMP") && i % 10 == 0) {
            std::printf("f%d down %d phase %.2f drop %.3f:", i, c.state().down, c.state().phase, c.state().lowered);
            for (const char* n : { "pelvis", "spine_03", "neck_01", "head", "upperarm_l", "hand_l", "hand_r", "thigh_l", "calf_l", "foot_l", "ball_l", "calf_r", "foot_r" }) {
                const int bi = boneOf(b.rig, n);
                if (bi < 0) continue;
                const glm::vec3 p(toWorld * w[static_cast<size_t>(bi)][3]);
                std::printf(" %s(%.2f %.2f %.2f)", n, p.x, p.y, p.z - at.z);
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
                r.hips, r.trunkPitch, r.worstSlide * 1000.0f, r.worstFloor * 1000.0f);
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
                fits.worstClear * 1000.0f, low.worstClear * 1000.0f, low.hips, side.worstClear * 1000.0f);
}

TEST(PlayerCrawl, CostsLittle) {
    Body& b = mannequin();
    if (!b.ok) GTEST_SKIP() << "UAL1_Standard.fbx not there";
    Crawl c(b.rig);
    const Crawl::RayQuery ray = cave(0.85f, 1.1f);
    const glm::mat4 toWorld = glm::rotate(glm::mat4(1.0f), glm::radians(b.yaw), glm::vec3(0, 1, 0));
    b.anim->update(1.0f / 60.0f);
    const kke::Pose clip = b.anim->pose();
    for (int i = 0; i < 60; ++i) { // faded in
        kke::Pose p = clip;
        c.apply(b.rig, p, toWorld, glm::vec3(0, 0, -1), 0.6f, 1.0f, b.shape, ray, 1.0f / 60.0f);
    }
    const int frames = 300;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < frames; ++i) {
        kke::Pose p = clip;
        c.apply(b.rig, p, toWorld, glm::vec3(0, 0, -1), 0.6f, 1.0f, b.shape, ray, 1.0f / 60.0f);
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / frames;
    std::printf("crawl: %.3f ms a frame (the pose, the fit's rays and capsules)\n", ms);
    EXPECT_LT(ms, 2.0) << "a debug or a slow machine may be slower; Release is far under this";
}
