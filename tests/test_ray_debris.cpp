// RigidWorld::raycastWithDebris: plain rays go through falling rubble
// (BodyDesc::debris); a bullet or a chisel has to hit it.
#include "khy/RigidWorld.h"

#include <gtest/gtest.h>

TEST(RigidWorld, OnlyTheDebrisRaySeesLooseRubble) {
    khy::RigidWorld::Settings ws;
    ws.threads = 0;
    khy::RigidWorld world(ws);
    khy::RigidWorld::BodyDesc ground;
    ground.shape = khy::RigidWorld::Shape::Box;
    ground.motion = khy::RigidWorld::Motion::Static;
    ground.halfExtents = glm::vec3(5.0f, 0.5f, 5.0f);
    ground.position = glm::vec3(0.0f, -0.5f, 0.0f);
    const auto g = world.add(ground);
    khy::RigidWorld::BodyDesc stone;
    stone.shape = khy::RigidWorld::Shape::Box;
    stone.halfExtents = glm::vec3(0.1f);
    stone.position = glm::vec3(0.0f, 0.1f, 0.0f);
    stone.debris = true;
    const auto s = world.add(stone);
    world.step(1.0f / 60.0f);
    const glm::vec3 from(0.0f, 1.0f, 0.0f), down(0.0f, -1.0f, 0.0f);
    EXPECT_EQ(world.raycast(from, down, 3.0f).body, g) << "a plain ray goes through rubble";
    const khy::RigidWorld::RayHit h = world.raycastWithDebris(from, down, 3.0f);
    ASSERT_TRUE(h.hit);
    EXPECT_EQ(h.body, s);
    EXPECT_NEAR(h.point.y, 0.2f, 0.02f);
    // The accept filter still applies: leaving the stone out finds the ground.
    EXPECT_EQ(world.raycastWithDebris(from, down, 3.0f, [s](khy::RigidWorld::BodyId b, khy::RigidWorld::Motion) { return b != s; }).body, g);
}
