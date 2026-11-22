// kke::Projectiles (bullets that fly, push, go through or bounce) and kke::Dents.
#include "kke/Dents.h"
#include "kke/Steps.h"
#include "kke/Projectiles.h"
#include "kke/RigidWorld.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace {

kke::RigidWorld::Settings single() {
    kke::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

enum : uint32_t { kWood = 1, kBrick = 2, kSteel = 3 };

kke::RigidWorld::BodyId wall(kke::RigidWorld& w, const glm::vec3& at, float thickness, uint32_t material, bool fixed = true) {
    kke::RigidWorld::BodyDesc d;
    d.shape = kke::RigidWorld::Shape::Box;
    d.motion = fixed ? kke::RigidWorld::Motion::Static : kke::RigidWorld::Motion::Dynamic;
    d.halfExtents = glm::vec3(1.0f, 1.0f, thickness * 0.5f);
    d.position = at;
    d.material = material;
    return w.add(d);
}

struct Range {
    kke::RigidWorld world{ single() };
    kke::Projectiles shots{ world };
    std::vector<kke::Projectiles::Hit> hits;
    Range() {
        shots.materialOf = [](uint32_t m) {
            return m == kWood ? kke::Projectiles::wood() : m == kSteel ? kke::Projectiles::steel() : kke::Projectiles::brick();
        };
        shots.onHit = [this](const kke::Projectiles::Hit& h) { hits.push_back(h); };
    }
    void run(float seconds) {
        for ([[maybe_unused]] const float t : kke::stepsBelow<float>(0.0f, seconds, 1.0f / 60.0f)) {
            world.step(1.0f / 60.0f);
            shots.step(1.0f / 60.0f);
        }
    }
};

} // namespace

TEST(Projectiles, ABulletDropsAndSlowsOnItsWay) {
    Range r;
    r.shots.fire(glm::vec3(0.0f, 10.0f, 0.0f), glm::vec3(0.0f, 0.0f, -380.0f), kke::Projectiles::pistol());
    r.run(0.5f);
    ASSERT_EQ(r.shots.shots().size(), 1u);
    const kke::Projectiles::Shot& s = r.shots.shots()[0];
    EXPECT_NEAR(s.position.y, 10.0f - 0.5f * 9.81f * 0.25f, 0.1f); // half a second of falling
    EXPECT_LT(glm::length(s.velocity), 380.0f * 0.85f);         // air drag
    EXPECT_GT(-s.position.z, 120.0f);
}

TEST(Projectiles, ItGoesThroughThinWoodButStopsInThickBrick) {
    Range r;
    wall(r.world, glm::vec3(0, 1, -5), 0.02f, kWood);
    wall(r.world, glm::vec3(0, 1, -10), 0.3f, kBrick);
    r.shots.fire(glm::vec3(0, 1, 0), glm::vec3(0, 0, -380.0f), kke::Projectiles::pistol());
    r.run(0.2f);
    // In and out of the plank, then stuck in the brick.
    ASSERT_EQ(r.hits.size(), 3u);
    EXPECT_TRUE(r.hits[0].through);
    EXPECT_TRUE(r.hits[1].exit);
    EXPECT_NEAR(r.hits[1].point.z, -5.01f, 0.005f);
    EXPECT_LT(r.hits[1].energy, r.hits[0].energy);
    EXPECT_TRUE(r.hits[2].stopped);
    // Each hit carries the bullet's mass: its momentum, for wearing a breakable down.
    for (const kke::Projectiles::Hit& h : r.hits) EXPECT_FLOAT_EQ(h.mass, kke::Projectiles::pistol().mass);
    EXPECT_NEAR(r.hits[1].energy, 0.5f * r.hits[1].mass * glm::dot(r.hits[1].velocity, r.hits[1].velocity), 1.0f);
    EXPECT_NEAR(r.hits[2].point.z, -9.85f, 0.005f);
    EXPECT_TRUE(r.shots.shots().empty());
}

TEST(Projectiles, ARifleGetsThroughBrickAPistolDoesNot) {
    for (int rifle = 0; rifle < 2; ++rifle) {
        Range r;
        wall(r.world, glm::vec3(0, 1, -10), 0.1f, kBrick);
        r.shots.fire(glm::vec3(0, 1, 0), glm::vec3(0, 0, rifle ? -850.0f : -380.0f), rifle ? kke::Projectiles::rifle() : kke::Projectiles::pistol());
        r.run(0.2f);
        ASSERT_FALSE(r.hits.empty());
        EXPECT_EQ(r.hits[0].through, rifle == 1) << (rifle ? "rifle" : "pistol");
    }
}

TEST(Projectiles, AGlancingShotBouncesOffSteel) {
    Range r;
    // A steel floor plate; shot at it 10 degrees off its surface.
    kke::RigidWorld::BodyDesc d;
    d.shape = kke::RigidWorld::Shape::Box;
    d.motion = kke::RigidWorld::Motion::Static;
    d.halfExtents = glm::vec3(5.0f, 0.01f, 5.0f);
    d.material = kSteel;
    r.world.add(d);
    const float a = glm::radians(10.0f);
    r.shots.fire(glm::vec3(0, 0.5f, 2.0f), glm::vec3(0, -std::sin(a), -std::cos(a)) * 380.0f, kke::Projectiles::pistol());
    r.run(0.1f);
    ASSERT_FALSE(r.hits.empty());
    EXPECT_TRUE(r.hits[0].ricochet);
    ASSERT_EQ(r.shots.shots().size(), 1u) << "it flies on";
    EXPECT_GT(r.shots.shots()[0].velocity.y, 0.0f) << "upwards, off the plate";
    // Head on, it stops in the steel.
    Range h;
    h.world.add(d);
    h.shots.fire(glm::vec3(0, 0.5f, 0), glm::vec3(0, -380.0f, 0), kke::Projectiles::pistol());
    h.run(0.05f);
    ASSERT_FALSE(h.hits.empty());
    EXPECT_TRUE(h.hits[0].stopped);
}

TEST(Projectiles, ItPushesWhatItHits) {
    Range r;
    kke::RigidWorld::BodyDesc d;
    d.shape = kke::RigidWorld::Shape::Box;
    d.halfExtents = glm::vec3(0.1f);
    d.mass = 1.0f;
    d.position = glm::vec3(0, 1, -3);
    d.material = kSteel; // stops it: all its momentum
    const auto box = r.world.add(d);
    r.shots.fire(glm::vec3(0, 1, 0), glm::vec3(0, 0, -380.0f), kke::Projectiles::pistol());
    r.shots.step(1.0f / 60.0f);
    // 8 g at ~380 m/s into 1 kg: ~3 m/s.
    EXPECT_NEAR(r.world.velocity(box).z, -0.008f * 380.0f, 0.4f);
}

TEST(Dents, AHitDimplesAPlateAndBothFacesMoveTogether) {
    kke::Dents plate = kke::Dents::box(glm::vec3(1.0f, 1.0f, 0.01f), 40);
    plate.maxDepth = 0.05f;
    const float moved = plate.dent(glm::vec3(0, 0, 0.005f), glm::vec3(0, 0, -1), 0.1f, 0.02f);
    EXPECT_NEAR(moved, 0.02f, 0.002f);
    // At the middle: the front face (was +5 mm) and the back (was -5 mm) both 2 cm further in.
    float front = -1.0f, back = 1.0f, far = 0.0f;
    for (size_t i = 0; i < plate.positions().size(); ++i) {
        const glm::vec3& p = plate.positions()[i];
        if (glm::length(glm::vec2(p.x, p.y)) < 0.01f) {
            front = std::max(front, p.z);
            back = std::min(back, p.z);
        }
        if (std::fabs(p.x) > 0.4f) far = std::max(far, std::fabs(std::fabs(p.z) - 0.005f));
    }
    EXPECT_NEAR(front, 0.005f - 0.02f, 0.003f);
    EXPECT_NEAR(back, -0.005f - 0.02f, 0.003f);
    EXPECT_LT(far, 1e-5f) << "away from the hit nothing moves";
    // Hit again and again: never deeper than maxDepth.
    for (int i = 0; i < 20; ++i) plate.dent(glm::vec3(0, 0, 0.0f), glm::vec3(0, 0, -1), 0.1f, 0.02f);
    EXPECT_LE(plate.deepest(), 0.05f + 1e-4f);
    // The dent's sides lean: normals there aren't straight out any more.
    bool leaning = false;
    for (size_t i = 0; i < plate.positions().size(); ++i)
        if (plate.positions()[i].z > -0.06f && std::fabs(plate.normals()[i].z) < 0.95f && glm::length(glm::vec2(plate.positions()[i])) < 0.09f) leaning = true;
    EXPECT_TRUE(leaning);
    plate.reset();
    EXPECT_EQ(plate.deepest(), 0.0f);
}
