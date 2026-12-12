// khy/VehicleDamage.h: what hits and water do to a vehicle (G438).
#include <gtest/gtest.h>

#include "khy/VehicleDamage.h"

using khy::VehicleDamage;

namespace {
const std::vector<glm::vec3> kWheels = { { 0.8f, 0.3f, 1.4f }, { -0.8f, 0.3f, 1.4f }, { 0.8f, 0.3f, -1.4f }, { -0.8f, 0.3f, -1.4f } };
}

TEST(VehicleDamage, OffTakesNothing) {
    VehicleDamage d;
    EXPECT_EQ(d.hit(30.0f, { 0, 0.5f, 2 }, { 0, 0, -1 }, kWheels), 0.0f);
    EXPECT_EQ(d.health, 1.0f);
    EXPECT_TRUE(d.dents.empty());
}

TEST(VehicleDamage, ASoftTouchCostsNothingAHardHitCostsHealthAndDents) {
    VehicleDamage d;
    d.on = true;
    EXPECT_EQ(d.hit(2.0f, { 0, 0.5f, 2 }, { 0, 0, -1 }, kWheels), 0.0f);
    EXPECT_EQ(d.health, 1.0f);
    const float hurt = d.hit(15.0f, { 0, 0.5f, 2 }, { 0, 0, -1 }, kWheels);
    EXPECT_GT(hurt, 0.05f);
    EXPECT_NEAR(d.health, 1.0f - hurt, 1e-6f);
    ASSERT_EQ(d.dents.size(), 1u);
    EXPECT_GT(d.dents[0].depth, 0.05f);
    EXPECT_LT(d.powerScale(), 1.0f);
    EXPECT_GE(d.powerScale(), 0.5f);
}

TEST(VehicleDamage, ACornerHitBendsThatWheelOnly) {
    VehicleDamage d;
    d.on = true;
    d.hit(14.0f, { 0.8f, 0.3f, 1.5f }, { 0, 0, -1 }, kWheels);
    EXPECT_GT(d.bent[0], 0.0f);
    EXPECT_EQ(d.bent[1], 0.0f);
    EXPECT_EQ(d.bent[3], 0.0f);
    EXPECT_LT(d.wheelGrip(0), 1.0f);
    EXPECT_EQ(d.wheelGrip(1), 1.0f);
}

TEST(VehicleDamage, ARapidSecondSmallHitIsOneHit) {
    VehicleDamage d;
    d.on = true;
    d.hit(8.0f, { 0, 0.5f, 2 }, { 0, 0, -1 }, kWheels);
    d.cooldown = 0.1f;
    EXPECT_EQ(d.hit(8.0f, { 0, 0.5f, 2 }, { 0, 0, -1 }, kWheels), 0.0f);
    EXPECT_EQ(d.hits, 1);
}

TEST(VehicleDamage, TotalledHasNoPowerAndRepairBringsItBack) {
    VehicleDamage d;
    d.on = true;
    for (int i = 0; i < 20; ++i) {
        d.cooldown = 0.0f;
        d.hit(25.0f, { 0, 0.5f, 2 }, { 0, 0, -1 }, kWheels);
    }
    EXPECT_TRUE(d.totalled());
    EXPECT_EQ(d.powerScale(), 0.0f);
    d.repair(1.0f);
    EXPECT_FALSE(d.totalled());
    EXPECT_EQ(d.health, 1.0f);
    EXPECT_TRUE(d.dents.empty());
    EXPECT_EQ(d.powerScale(), 1.0f);
}

TEST(VehicleDamage, WaterOverTheEngineDrownsItAfterAWhileAndOnlyRepairDriesIt) {
    VehicleDamage d;
    d.on = true;
    d.soak(0.3f, 5.0f); // shallow: nothing, however long
    EXPECT_FALSE(d.drowned);
    d.soak(1.0f, 0.5f);
    EXPECT_FALSE(d.drowned);
    d.soak(1.0f, 0.8f);
    EXPECT_TRUE(d.drowned);
    EXPECT_EQ(d.powerScale(), 0.0f);
    d.soak(-1.0f, 10.0f); // out of the water: still stalled
    EXPECT_TRUE(d.drowned);
    d.repair(1.0f);
    EXPECT_FALSE(d.drowned);
    EXPECT_EQ(d.powerScale(), 1.0f);
}

TEST(VehicleDamage, ADipThatEndsInTimeDoesNotDrown) {
    VehicleDamage d;
    d.on = true;
    d.soak(1.0f, 1.0f);
    d.soak(-1.0f, 1.0f); // out: the count falls
    d.soak(1.0f, 1.0f);
    EXPECT_FALSE(d.drowned);
}

TEST(VehicleDamage, PartRepairMendsHealthButKeepsTheDents) {
    VehicleDamage d;
    d.on = true;
    d.hit(20.0f, { 0, 0.5f, 2 }, { 0, 0, -1 }, kWheels);
    const float before = d.health;
    d.repair(0.05f);
    EXPECT_GT(d.health, before);
    EXPECT_FALSE(d.dents.empty());
}

TEST(VehicleDamage, TheDentListIsCapped) {
    VehicleDamage d;
    d.on = true;
    d.toughness = 20.0f;
    for (int i = 0; i < 100; ++i) {
        d.cooldown = 0.0f;
        d.hit(12.0f, { 0, 0.5f, 2.0f + 0.01f * float(i) }, { 0, 0, -1 }, kWheels);
    }
    EXPECT_LE(d.dents.size(), VehicleDamage::kMaxDents);
}

TEST(VehicleDamage, HardBrakingIsNotAHitButAWallIs) {
    VehicleDamage d;
    d.on = true;
    glm::vec3 pushed(0.0f);
    float speed = 20.0f;
    const float dt = 1.0f / 60.0f;
    for (int i = 0; i < 120; ++i) { // 1.2 g of braking for 2 s
        speed = std::max(0.0f, speed - 12.0f * dt);
        EXPECT_EQ(d.impactFromVelocity({ 0, 0, speed }, dt, pushed), 0.0f);
    }
    for (int i = 0; i < 120; ++i) { // up to 12 m/s again at 6 m/s^2
        speed = std::min(12.0f, speed + 6.0f * dt);
        EXPECT_EQ(d.impactFromVelocity({ 0, 0, speed }, dt, pushed), 0.0f);
    }
    // 12 m/s to a stop in one frame
    const float hit = d.impactFromVelocity({ 0, 0, 0.5f }, dt, pushed);
    EXPECT_GT(hit, 10.0f);
    EXPECT_LT(pushed.z, 0.0f); // pushed back, against the way it went
    EXPECT_EQ(d.impactFromVelocity({ 0, 0, 0.0f }, dt, pushed), 0.0f); // once
}

TEST(VehicleDamage, ALandingOrAClimbIsNotAHit) {
    VehicleDamage d;
    glm::vec3 pushed(0.0f);
    for (int i = 0; i < 30; ++i) EXPECT_EQ(d.impactFromVelocity({ 0, i < 15 ? -9.0f : 0.0f, 8.0f }, 1.0f / 60.0f, pushed), 0.0f);
}
