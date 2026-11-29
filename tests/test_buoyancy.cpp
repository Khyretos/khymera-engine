#include "khy/Buoyancy.h"

#include <gtest/gtest.h>

namespace {

khy::WaterSurface still(float height) {
    return [height](float, float, glm::vec3& flow) {
        flow = glm::vec3(0.0f);
        return height;
    };
}

glm::vec3 total(const std::vector<khy::BuoyancyPoint>& pts) {
    glm::vec3 f(0.0f);
    for (const auto& p : pts) f += p.force;
    return f;
}

} // namespace

// Fully under water: lifted by the weight of the water it displaces.
TEST(Buoyancy, SubmergedBoxIsLiftedByItsVolumeOfWater) {
    khy::BuoyancyBox b;
    b.halfExtents = glm::vec3(0.5f); // 1 m^3
    b.center = glm::vec3(0.0f, -2.0f, 0.0f);
    khy::BuoyancySettings s;
    std::vector<khy::BuoyancyPoint> pts;
    EXPECT_NEAR(khy::boxBuoyancy(b, s, still(0.0f), pts), 1.0f, 1e-5f);
    EXPECT_EQ(pts.size(), 27u);
    EXPECT_NEAR(total(pts).y, 1000.0f * 9.81f, 1.0f);
}

TEST(Buoyancy, AboveTheWaterNothing) {
    khy::BuoyancyBox b;
    b.center = glm::vec3(0.0f, 2.0f, 0.0f);
    std::vector<khy::BuoyancyPoint> pts;
    EXPECT_EQ(khy::boxBuoyancy(b, khy::BuoyancySettings{}, still(0.0f), pts), 0.0f);
    EXPECT_TRUE(pts.empty());
}

// Half in: half the lift. A box of wood (500 kg/m^3) floats like that.
TEST(Buoyancy, HalfInHalfTheLift) {
    khy::BuoyancyBox b;
    b.halfExtents = glm::vec3(0.5f);
    khy::BuoyancySettings s;
    std::vector<khy::BuoyancyPoint> pts;
    EXPECT_NEAR(khy::boxBuoyancy(b, s, still(0.0f), pts), 0.5f, 1e-5f);
    EXPECT_NEAR(total(pts).y, 0.5f * 1000.0f * 9.81f, 1.0f);
}

// Drag: sinking through still water is slowed; a current pushes along.
TEST(Buoyancy, DragFollowsTheWater) {
    khy::BuoyancyBox b;
    b.halfExtents = glm::vec3(0.5f);
    b.center = glm::vec3(0.0f, -2.0f, 0.0f);
    b.velocity = glm::vec3(0.0f, -1.0f, 0.0f);
    khy::BuoyancySettings s;
    s.gravity = glm::vec3(0.0f); // drag alone
    std::vector<khy::BuoyancyPoint> pts;
    khy::boxBuoyancy(b, s, still(0.0f), pts);
    EXPECT_NEAR(total(pts).y, 1000.0f * s.drag, 1.0f);
    b.velocity = glm::vec3(0.0f);
    khy::boxBuoyancy(b, s, [](float, float, glm::vec3& flow) { flow = glm::vec3(0.5f, 0, 0); return 0.0f; }, pts);
    EXPECT_NEAR(total(pts).x, 1000.0f * s.drag * 0.5f, 1.0f);
}

// A tilted box gets pushes that turn it back upright (net torque).
TEST(Buoyancy, TiltedBoxGetsARightingTorque) {
    khy::BuoyancyBox b;
    b.halfExtents = glm::vec3(1.0f, 0.2f, 0.5f); // a raft
    b.rotation = glm::angleAxis(glm::radians(20.0f), glm::vec3(0, 0, 1)); // +X side up
    khy::BuoyancySettings s;
    std::vector<khy::BuoyancyPoint> pts;
    khy::boxBuoyancy(b, s, still(0.0f), pts);
    glm::vec3 torque(0.0f);
    for (const auto& p : pts) torque += glm::cross(p.point - b.center, p.force);
    EXPECT_LT(torque.z, 0.0f); // turning back (-Z), toward level
}
