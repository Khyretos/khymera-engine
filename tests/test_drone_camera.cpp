// The drone camera (kke/DroneCamera.h, task 217): it speeds up and glides
// instead of starting and stopping dead, the same on every frame rate,
// turns smoothly, never goes under the ground and is faster up high.
#include "kke/DroneCamera.h"
#include "kke/InputMap.h"
#include "kke/modules/DroneCameraModule.h"

#include <glm/gtc/constants.hpp>
#include <gtest/gtest.h>

#include <cmath>

using namespace kke;

namespace {

DroneCamera flat(float height = 10.0f) {
    DroneCamera d;
    d.position = { 0.0f, height, 0.0f };
    return d;
}

const DroneCamera::GroundFn kGround = [](float, float, float& y) {
    y = 0.0f;
    return true;
};

// Flies `seconds` forward at full stick in steps of `dt`.
float flyFor(DroneCamera& d, float seconds, float dt, const DroneCamera::Input& in) {
    const int steps = static_cast<int>(std::lround(seconds / dt));
    for (int i = 0; i < steps; ++i) d.update(dt, in, kGround);
    return -d.position.z;
}

} // namespace

TEST(DroneCamera, StartsWhereTheCameraLooks) {
    Camera c;
    c.position = { 1.0f, 20.0f, 3.0f };
    c.target = { 11.0f, 20.0f, 3.0f }; // east
    c.fovDegrees = 50.0f;
    const DroneCamera d = DroneCamera::from(c);
    EXPECT_NEAR(d.yaw, glm::half_pi<float>(), 1e-4f);
    EXPECT_NEAR(d.pitch, 0.0f, 1e-4f);
    EXPECT_FLOAT_EQ(d.fovDegrees, 50.0f);
    Camera out;
    d.applyTo(out);
    EXPECT_NEAR(out.position.x, 1.0f, 1e-5f);
    EXPECT_GT(out.target.x, out.position.x);
}

TEST(DroneCamera, SpeedsUpAndGlidesToAStopInsteadOfJumping) {
    DroneCamera d = flat();
    DroneCamera::Input go;
    go.move = { 0.0f, 1.0f };
    d.update(1.0f / 60.0f, go, kGround);
    // Not at full speed on the first frame...
    EXPECT_GT(d.speedNow(), 0.0f);
    EXPECT_LT(d.speedNow(), d.settings.speed * 0.2f);
    flyFor(d, 2.0f, 1.0f / 60.0f, go);
    // ...but there within a couple of time constants.
    EXPECT_NEAR(d.speedNow(), d.settings.speed, d.settings.speed * 0.02f);
    // Let go: it keeps gliding a moment, then rests.
    const DroneCamera::Input none;
    d.update(1.0f / 60.0f, none, kGround);
    EXPECT_GT(d.speedNow(), d.settings.speed * 0.9f);
    const float before = d.position.z;
    flyFor(d, 4.0f, 1.0f / 60.0f, none);
    EXPECT_LT(d.position.z, before - 1.0f); // it coasted on
    EXPECT_LT(d.speedNow(), 0.01f);
}

TEST(DroneCamera, TheSameFlightOnEveryFrameRate) {
    DroneCamera::Input go;
    go.move = { 0.0f, 1.0f };
    DroneCamera a = flat(), b = flat();
    const float at30 = flyFor(a, 1.0f, 1.0f / 30.0f, go);
    const float at144 = flyFor(b, 1.0f, 1.0f / 144.0f, go);
    EXPECT_NEAR(at30, at144, 0.25f); // centimetres apart after a second of speeding up
}

TEST(DroneCamera, ClimbsAndDropsButNeverUnderTheGround) {
    DroneCamera d = flat(2.0f);
    DroneCamera::Input up;
    up.rise = 1.0f;
    flyFor(d, 1.0f, 1.0f / 60.0f, up);
    EXPECT_GT(d.position.y, 4.0f);
    DroneCamera::Input down;
    down.rise = -1.0f;
    flyFor(d, 10.0f, 1.0f / 60.0f, down);
    EXPECT_NEAR(d.position.y, d.settings.minHeight, 1e-3f);
}

TEST(DroneCamera, FasterHighUp) {
    DroneCamera low = flat(5.0f), high = flat(200.0f);
    DroneCamera::Input go;
    go.move = { 0.0f, 1.0f };
    flyFor(low, 3.0f, 1.0f / 60.0f, go);
    flyFor(high, 3.0f, 1.0f / 60.0f, go);
    EXPECT_GT(high.speedNow(), low.speedNow() * 5.0f);
    high.settings.heightSpeed = 0.0f; // off: the same speed everywhere
    flyFor(high, 8.0f, 1.0f / 60.0f, go);
    EXPECT_NEAR(high.speedNow(), low.speedNow(), 0.1f);
}

TEST(DroneCamera, BoostMultipliesTheSpeed) {
    DroneCamera d = flat();
    DroneCamera::Input go;
    go.move = { 0.0f, 1.0f };
    go.boost = true;
    flyFor(d, 3.0f, 1.0f / 60.0f, go);
    EXPECT_NEAR(d.speedNow(), d.settings.speed * d.settings.boost, 0.2f);
}

TEST(DroneCamera, AJerkOfTheMouseBecomesASmoothTurn) {
    DroneCamera d = flat();
    DroneCamera::Input in;
    in.lookPixels = { 200.0f, 0.0f };
    d.update(1.0f / 60.0f, in, kGround);
    const float want = 200.0f * d.settings.lookSensitivity;
    EXPECT_GT(d.yaw, 0.0f);
    EXPECT_LT(d.yaw, want * 0.5f); // part of it this frame
    const DroneCamera::Input none;
    for (int i = 0; i < 60; ++i) d.update(1.0f / 60.0f, none, kGround);
    EXPECT_NEAR(d.yaw, want, 1e-3f); // all of it in the end
}

TEST(DroneCamera, StickTurnsEaseInAndStopWhenLetGo) {
    DroneCamera d = flat();
    DroneCamera::Input in;
    in.turn = { 1.0f, 0.0f };
    d.update(1.0f / 60.0f, in, kGround);
    const float first = d.yaw;
    for (int i = 0; i < 60; ++i) d.update(1.0f / 60.0f, in, kGround);
    const float settled = d.yaw;
    for (int i = 0; i < 30; ++i) d.update(1.0f / 60.0f, in, kGround);
    const float rate = std::remainder(d.yaw - settled, glm::two_pi<float>()) / 0.5f;
    EXPECT_GT(first, 0.0f);
    EXPECT_LT(first, glm::radians(d.settings.turnRate) / 60.0f); // eased in
    EXPECT_NEAR(rate, glm::radians(d.settings.turnRate), 0.15f);
    const DroneCamera::Input none;
    for (int i = 0; i < 60; ++i) d.update(1.0f / 60.0f, none, kGround);
    const float rest = d.yaw;
    d.update(1.0f / 60.0f, none, kGround);
    EXPECT_FLOAT_EQ(d.yaw, rest);
}

TEST(DroneCamera, PitchStopsShortOfStraightUpAndDown) {
    DroneCamera d = flat();
    DroneCamera::Input in;
    in.lookPixels = { 0.0f, -100000.0f }; // far up
    for (int i = 0; i < 60; ++i) d.update(1.0f / 60.0f, i == 0 ? in : DroneCamera::Input{}, kGround);
    EXPECT_NEAR(d.pitch, glm::radians(d.settings.pitchMax), 1e-4f);
}

TEST(DroneCamera, TheWheelMovesASmoothStepAlongTheView) {
    DroneCamera d = flat(20.0f);
    d.pitch = glm::radians(-30.0f);
    DroneCamera::Input in;
    in.zoom = 1.0f;
    d.update(1.0f / 60.0f, in, kGround);
    const float early = 20.0f - d.position.y;
    for (int i = 0; i < 60; ++i) d.update(1.0f / 60.0f, DroneCamera::Input{}, kGround);
    const float moved = glm::length(d.position - glm::vec3(0.0f, 20.0f, 0.0f));
    EXPECT_NEAR(moved, (20.0f + 2.0f) * d.settings.zoomStep, 0.05f);
    EXPECT_LT(early, moved * 0.5f);
}

TEST(DroneCamera, ALongHitchDoesNotFlingIt) {
    DroneCamera d = flat();
    DroneCamera::Input go;
    go.move = { 0.0f, 1.0f };
    flyFor(d, 2.0f, 1.0f / 60.0f, go);
    const glm::vec3 before = d.position;
    d.update(5.0f, go, kGround); // a five-second load
    EXPECT_LT(glm::length(d.position - before), d.settings.speed * 0.11f);
}

TEST(DroneCamera, FollowIsTheExactExponentialStep) {
    EXPECT_FLOAT_EQ(DroneCamera::follow(0.0f, 0.3f), 0.0f);
    EXPECT_FLOAT_EQ(DroneCamera::follow(0.1f, 0.0f), 1.0f);
    // Two half steps make one whole step.
    const float half = DroneCamera::follow(0.05f, 0.3f);
    EXPECT_NEAR(1.0f - (1.0f - half) * (1.0f - half), DroneCamera::follow(0.1f, 0.3f), 1e-6f);
}

TEST(DroneCamera, ModuleActionsLiveInTheirOwnContext) {
    InputMap m;
    DroneCameraModule::defineActions(m);
    ASSERT_NE(m.action("camera.drone"), nullptr);
    ASSERT_NE(m.action("drone.move"), nullptr);
    EXPECT_EQ(m.action("drone.move")->context, "drone");
    EXPECT_EQ(m.action("camera.drone")->context, "drone.toggle");
    EXPECT_FALSE(m.contextEnabled("drone")); // off until it flies
    EXPECT_FALSE(m.bindingsFor("camera.drone").empty());
    // Twice changes nothing.
    const size_t n = m.bindingsFor("drone.move").size();
    DroneCameraModule::defineActions(m);
    EXPECT_EQ(m.bindingsFor("drone.move").size(), n);
}
