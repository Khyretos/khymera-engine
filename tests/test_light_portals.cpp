// ENG-F17: light portals (kke/LightPortals.h): a window's form factor and
// the sky it lets into a room.

#include "kke/LightPortals.h"
#include "kke/Sky.h"

#include <gtest/gtest.h>

#include <cmath>

using kke::LightPortal;
using kke::LightPortals;

namespace {

// A 2 x 2 m window at the origin in the z = 0 plane, the room on +z.
LightPortal window() {
    LightPortal w;
    w.center = glm::vec3(0.0f);
    w.halfU = glm::vec3(1.0f, 0.0f, 0.0f);
    w.halfV = glm::vec3(0.0f, 1.0f, 0.0f);
    w.normal = glm::vec3(0.0f, 0.0f, 1.0f);
    w.roomMin = glm::vec3(-3.0f, -1.5f, 0.0f);
    w.roomMax = glm::vec3(3.0f, 1.5f, 6.0f);
    return w;
}

} // namespace

TEST(LightPortals, RightInFrontAWindowFillsNearlyEverything) {
    // Just behind the glass, facing it: the window covers almost the whole hemisphere.
    EXPECT_GT(kke::portalFormFactor(window(), glm::vec3(0, 0, 0.01f), glm::vec3(0, 0, -1)), 0.97f);
}

TEST(LightPortals, FarAwayItIsAreaTimesCosineOverPiDistanceSquared) {
    const float d = 20.0f;
    const float f = kke::portalFormFactor(window(), glm::vec3(0, 0, d), glm::vec3(0, 0, -1));
    EXPECT_NEAR(f, 4.0f / (3.14159265f * d * d), 1e-4f);
}

TEST(LightPortals, NothingBehindItOrFacingAway) {
    EXPECT_EQ(kke::portalFormFactor(window(), glm::vec3(0, 0, -2), glm::vec3(0, 0, 1)), 0.0f); // outside the room
    EXPECT_EQ(kke::portalFormFactor(window(), glm::vec3(0, 0, 2), glm::vec3(0, 0, 1)), 0.0f);  // facing into the room
}

TEST(LightPortals, AWallBesideTheWindowGetsLessThanTheFloorInFrontOfIt) {
    const LightPortal w = window();
    const float sideWall = kke::portalFormFactor(w, glm::vec3(2.9f, 0.0f, 0.5f), glm::vec3(-1, 0, 0));
    const float floor = kke::portalFormFactor(w, glm::vec3(0.0f, -1.4f, 1.0f), glm::vec3(0, 1, 0));
    const float facing = kke::portalFormFactor(w, glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0, 0, -1)); // a metre in front, facing it
    EXPECT_GT(floor, sideWall);
    EXPECT_GT(facing, floor);
}

TEST(LightPortals, ARoomGetsTheSkyOnlyThroughItsWindows) {
    const kke::SkySH sky = kke::SkySH::constant(glm::vec3(1.0f));
    LightPortals set;
    set.portals.push_back(window());
    const glm::vec3 outside = kke::ambientWithPortals(set, glm::vec3(10, 0, 3), glm::vec3(0, 1, 0), sky);
    EXPECT_NEAR(outside.g, 1.0f, 1e-4f); // not in the room: the sky as it is
    const glm::vec3 deep = kke::ambientWithPortals(set, glm::vec3(0, 0, 5.5f), glm::vec3(0, 0, 1), sky);
    EXPECT_NEAR(deep.g, set.leak, 1e-4f); // facing away from the window: the leak alone
    const glm::vec3 lit = kke::ambientWithPortals(set, glm::vec3(0, 0, 2), glm::vec3(0, 0, -1), sky);
    EXPECT_GT(lit.g, deep.g * 2.0f);
    EXPECT_LT(lit.g, 1.0f);
    set.portals[0].intensity = 2.0f;
    set.portals[0].tint = glm::vec3(1.0f, 0.5f, 0.5f);
    const glm::vec3 brighter = kke::ambientWithPortals(set, glm::vec3(0, 0, 2), glm::vec3(0, 0, -1), sky);
    EXPECT_NEAR(brighter.g - set.leak, (lit.g - set.leak), 1e-4f); // 2 x 0.5
    EXPECT_NEAR(brighter.r - set.leak, 2.0f * (lit.r - set.leak), 1e-4f);
}
