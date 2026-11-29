// G45: Level panel shapes collide as themselves (khy/Level.h levelCollisionBoxes, LevelBox::points).
#include "khy/Level.h"
#include "khy/RigidWorld.h"

#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <cstdio>

namespace {
khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}
} // namespace

// G45: a ball dropped on a Level panel ramp rolls down it (the exact hull of blockout.boxes' points); on the box round
// the ramp it would lie still on top.
TEST(LevelCollision, ABallRollsDownALevelRamp) {
    khy::Level level;
    khy::LevelBrush ramp;
    ramp.shape = khy::LevelShape::Wedge;
    ramp.position = glm::vec3(0.0f, 1.0f, 0.0f);
    ramp.size = glm::vec3(3.0f, 2.0f, 6.0f); // up toward +z
    level.brushes.push_back(ramp);
    const std::vector<khy::LevelBox> boxes = khy::levelCollisionBoxes(level);
    ASSERT_EQ(boxes.size(), 1u);
    ASSERT_FALSE(boxes[0].points.empty());
    khy::RigidWorld w(single());
    khy::RigidWorld::BodyDesc g;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(20.0f, 0.5f, 20.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
    khy::RigidWorld::BodyDesc r;
    r.motion = khy::RigidWorld::Motion::Static;
    r.shape = khy::RigidWorld::Shape::ConvexHull;
    r.points = boxes[0].points;
    r.position = boxes[0].position;
    r.rotation = glm::angleAxis(glm::radians(boxes[0].yaw), glm::vec3(0, 1, 0));
    w.add(r);
    khy::RigidWorld::BodyDesc ball;
    ball.shape = khy::RigidWorld::Shape::Sphere;
    ball.radius = 0.25f;
    ball.position = glm::vec3(0.0f, 2.6f, 2.5f); // over the high end
    const auto b = w.add(ball);
    for (int i = 0; i < 240; ++i) w.step(1.0f / 60.0f);
    const glm::vec3 at = w.position(b);
    std::printf("[ ramp ] the ball is at z %.2f, y %.2f after 4 s\n", double(at.z), double(at.y));
    EXPECT_LT(at.z, -2.0f) << "it rolled down toward -z and off the low end";
    EXPECT_LT(at.y, 0.6f) << "down on the ground";
}
