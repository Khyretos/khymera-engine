// kke::ShotTrails: a bullet leaves a streak over the stretch it flew, the
// last one ending where it hit, and the streaks fade out.
#include "kke/Projectiles.h"
#include "kke/RigidWorld.h"
#include "kke/ShotTrails.h"

#include <gtest/gtest.h>

#include <algorithm>

TEST(ShotTrails, ABulletLeavesAStreakToWhereItHitThatFades) {
    kke::RigidWorld::Settings ws;
    ws.threads = 0;
    kke::RigidWorld world(ws);
    kke::RigidWorld::BodyDesc wall;
    wall.shape = kke::RigidWorld::Shape::Box;
    wall.motion = kke::RigidWorld::Motion::Static;
    wall.halfExtents = glm::vec3(2.0f, 2.0f, 0.5f);
    wall.position = glm::vec3(0.0f, 0.0f, -30.0f);
    world.add(wall);
    kke::Projectiles shots(world);
    kke::ShotTrails trails;
    bool hit = false;
    glm::vec3 hitAt(0.0f);
    shots.onHit = [&](const kke::Projectiles::Hit& h) {
        trails.hit(h);
        hit = true;
        hitAt = h.point;
        EXPECT_LT(glm::length(h.from - h.point), 400.0f * (1.0f / 60.0f) + 0.01f) << "from: where this step's stretch began";
    };
    shots.fire(glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, -380.0f), kke::Projectiles::pistol());
    const float dt = 1.0f / 60.0f;
    int steps = 0;
    while (!hit && steps++ < 30) {
        shots.step(dt);
        trails.flown(shots);
        trails.update(0.0f);
    }
    ASSERT_TRUE(hit);
    EXPECT_NEAR(hitAt.z, -29.5f, 0.01f);
    EXPECT_GE(trails.count(), 4u) << "one streak a step, 380 m/s over 29.5 m is 5 steps";
    std::vector<kke::Vertex> v;
    std::vector<uint32_t> idx;
    trails.build(glm::vec3(3.0f, 1.0f, 0.0f), v, idx);
    EXPECT_EQ(v.size(), trails.count() * 4);
    EXPECT_EQ(idx.size(), trails.count() * 12);
    float far = 0.0f;
    for (const kke::Vertex& x : v) far = std::min(far, x.position.z);
    EXPECT_NEAR(far, -29.5f, 0.05f) << "the last streak ends on the wall";
    trails.update(trails.settings.life);
    EXPECT_EQ(trails.count(), 0u);
}
