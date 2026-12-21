// Task 156k: the city's leftovers after 156j (demos/crowd_demo). The interior walk keeps a body's
// width off the walls (TownWalk.h: it cut through a wall's edge in the lobby, PC run 2026-11-15
// 21:20), and every lift wall faces its landing, so POLYGON Office's lift wall, which carries its shaft
// 2.5 m deep behind it, never stands its shaft in the landing.

#include "../demos/crowd_demo/src/TownLayout.h"
#include "../demos/crowd_demo/src/TownWalk.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {

using namespace khy_crowd;

KitPiece wall(KitRole role, glm::vec2 from, float yaw) {
    KitPiece p;
    p.role = role;
    p.pos = { from.x, 0.0f, from.y };
    p.yaw = yaw;
    return p;
}

// Two rooms side by side along x, 5 x 5 m each, a wall between them at x = 5 with a doorway in its
// second module (z 2.5..5): yaw 90 runs a wall along -z, so its pivot is the run's +z end.
std::vector<KitPiece> twoRooms() {
    std::vector<KitPiece> kit;
    kit.push_back(wall(KitRole::InnerWall, { 5.0f, 2.5f }, 90.0f));
    kit.push_back(wall(KitRole::InnerDoor, { 5.0f, 5.0f }, 90.0f));
    return kit;
}

// The least distance from any point of the polyline (from, route...) to the segment a..b.
float closest(glm::vec2 from, const std::vector<glm::vec2>& route, glm::vec2 a, glm::vec2 b) {
    float best = 1e9f;
    glm::vec2 p = from;
    for (const glm::vec2& q : route) {
        for (int k = 0; k <= 50; ++k) {
            const glm::vec2 x = glm::mix(p, q, static_cast<float>(k) / 50.0f);
            const glm::vec2 ab = b - a;
            const float t = std::clamp(glm::dot(x - a, ab) / glm::dot(ab, ab), 0.0f, 1.0f);
            best = std::min(best, glm::length(x - (a + ab * t)));
        }
        p = q;
    }
    return best;
}

} // namespace

TEST(Town156k, WalkGoesThroughTheDoorwayNotTheWall) {
    const WalkPlan plan = walkPlan(twoRooms(), 0, { 5.0f, 2.5f }, 20.0f);
    ASSERT_EQ(plan.doors.size(), 1u);
    EXPECT_NEAR(plan.doors[0].mid.x, 5.0f, 1e-4f);
    EXPECT_NEAR(plan.doors[0].mid.y, 3.75f, 1e-4f);
    // From room A's near corner to room B's: the straight line crosses the solid module (z 0..2.5).
    const glm::vec2 from(2.0f, 0.6f), to(8.0f, 0.6f);
    EXPECT_FALSE(walkClear(plan, from, to, 0.3f));
    const std::vector<glm::vec2> route = walkRoute(plan, from, to, 0.3f);
    ASSERT_GE(route.size(), 2u);
    EXPECT_NEAR(route.back().x, to.x, 1e-4f);
    // Never nearer the solid stretch than the body's width.
    EXPECT_GE(closest(from, route, { 5.0f, 0.0f }, { 5.0f, 3.3f }), 0.3f);
    // A clear line stays one straight leg.
    EXPECT_EQ(walkRoute(plan, { 1.0f, 1.0f }, { 4.0f, 4.0f }, 0.3f).size(), 1u);
}

TEST(Town156k, CameraIsKeptOffAWall) {
    const WalkPlan plan = walkPlan(twoRooms(), 0, { 5.0f, 2.5f }, 20.0f);
    const glm::vec2 p = walkKeepClear(plan, { 4.95f, 1.0f }, 0.25f);
    EXPECT_LE(p.x, 5.0f - 0.25f - 0.05f) << "pushed back to its own side";
    EXPECT_NEAR(p.y, 1.0f, 1e-3f);
    // In the doorway's middle it stays put.
    const glm::vec2 q = walkKeepClear(plan, { 5.0f, 3.75f }, 0.25f);
    EXPECT_NEAR(q.x, 5.0f, 1e-4f);
}

// Every lift wall of the default town faces its landing: its +z points away from the shaft's cell.
TEST(Town156k, LiftWallsFaceTheirLanding) {
    const TownLayout town = buildTown(TownOptions{});
    int lifts = 0, wrong = 0;
    for (const KitPiece& door : town.kit) {
        if (door.role != KitRole::ElevatorDoor) continue;
        for (const KitPiece& car : town.kit) {
            if (car.role != KitRole::ElevatorCar || car.unit != door.unit) continue;
            const float ca = glm::radians(car.yaw);
            const glm::vec3 centre = car.pos + glm::vec3(std::cos(ca) + std::sin(ca), 0.0f, -std::sin(ca) + std::cos(ca)) * (0.5f * kKitModule);
            const float a = glm::radians(door.yaw);
            const glm::vec3 mid = door.pos + glm::vec3(std::cos(a), 0.0f, -std::sin(a)) * (0.5f * kKitModule);
            const glm::vec3 out(std::sin(a), 0.0f, std::cos(a));
            ++lifts;
            if (glm::dot(glm::vec3(mid.x - centre.x, 0.0f, mid.z - centre.z), out) <= 0.0f) ++wrong;
            break;
        }
    }
    std::printf("[ 156k ] lift walls: %d, %d facing their shaft\n", lifts, wrong);
    EXPECT_GT(lifts, 0);
    EXPECT_EQ(wrong, 0);
}

// Every lift car's open front (its variant: the doorway's side, as the cell edge directions +z, +x,
// -z, -x, turned with the car) looks at its landing door: from the landing you see into the car.
TEST(Town156k, LiftCarsOpenToTheirDoor) {
    const TownLayout town = buildTown(TownOptions{});
    int cars = 0, wrong = 0;
    for (const KitPiece& car : town.kit) {
        if (car.role != KitRole::ElevatorCar) continue;
        const float ca = glm::radians(car.yaw);
        const glm::vec3 centre = car.pos + glm::vec3(std::cos(ca) + std::sin(ca), 0.0f, -std::sin(ca) + std::cos(ca)) * (0.5f * kKitModule);
        const float fa = ca + glm::radians(static_cast<float>(car.variant % 4) * 90.0f);
        const glm::vec3 front(std::sin(fa), 0.0f, std::cos(fa));
        for (const KitPiece& door : town.kit) {
            if (door.role != KitRole::ElevatorDoor || door.unit != car.unit || door.storey != car.storey) continue;
            const float a = glm::radians(door.yaw);
            const glm::vec3 mid = door.pos + glm::vec3(std::cos(a), 0.0f, -std::sin(a)) * (0.5f * kKitModule);
            const glm::vec3 to = glm::normalize(glm::vec3(mid.x - centre.x, 0.0f, mid.z - centre.z));
            ++cars;
            if (glm::dot(to, front) < 0.9f) {
                ++wrong;
                if (wrong <= 3) std::printf("[ 156k ] unit %d car front (%.2f, %.2f), door at (%.2f, %.2f)\n", car.unit, double(front.x), double(front.z), double(to.x), double(to.z));
            }
            break;
        }
    }
    std::printf("[ 156k ] lift cars: %d, %d not open to their door\n", cars, wrong);
    EXPECT_GT(cars, 0);
    EXPECT_EQ(wrong, 0);
}
