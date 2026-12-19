#include "khy/CameraCutout.h"
#include "khy/CameraRig.h"
#include "khy/LightingBlock.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

namespace {
// A wall at z = +1 (everything behind the character, who looks along -Z).
float wallBehind(const glm::vec3& from, const glm::vec3& dir, float maxD) {
    if (dir.z <= 1e-6f) return maxD;
    float d = (1.0f - from.z) / dir.z;
    return d >= 0.0f && d < maxD ? d : maxD;
}
float nothing(const glm::vec3&, const glm::vec3&, float maxD) { return maxD; }
} // namespace

TEST(CameraRig, FirstPersonSitsAtEyeHeight) {
    khy::CameraRig rig;
    rig.settings.avoidWalls = true; // the old behaviour these tests are about (NeverMovesOnItsOwn: the default)
    rig.mode = khy::CameraRig::Mode::FirstPerson;
    rig.pitch = 0.0f;
    khy::Camera cam;
    rig.update(0.016f, glm::vec3(2, 0, 3), nothing, cam);
    EXPECT_NEAR(cam.position.y, rig.settings.eyeHeight, 1e-5f);
    EXPECT_NEAR(cam.target.z - cam.position.z, -1.0f, 1e-4f); // looking along -Z
}

TEST(CameraRig, SpringArmShortensAtWallsAndGrowsBackSmoothly) {
    khy::CameraRig rig;
    rig.settings.avoidWalls = true; // the old behaviour these tests are about (NeverMovesOnItsOwn: the default)
    rig.settings.shoulderOffset = 0.0f;
    rig.settings.positionLag = 0.0f;
    rig.pitch = 0.0f;
    khy::Camera cam;
    rig.update(0.016f, glm::vec3(0.0f), nothing, cam);
    EXPECT_NEAR(rig.currentArmLength(), rig.settings.armLength, 1e-4f);
    // A wall 1 m behind: the arm snaps in, the camera stays in front of it.
    rig.update(0.016f, glm::vec3(0.0f), wallBehind, cam);
    EXPECT_LT(cam.position.z, 1.0f);
    EXPECT_NEAR(rig.currentArmLength(), 1.0f - rig.settings.probeRadius, 1e-3f);
    // Wall gone: the arm grows back at armReturnSpeed, not instantly.
    rig.update(0.1f, glm::vec3(0.0f), nothing, cam);
    EXPECT_LT(rig.currentArmLength(), rig.settings.armLength);
    for (int i = 0; i < 100; ++i) rig.update(0.1f, glm::vec3(0.0f), nothing, cam);
    EXPECT_NEAR(rig.currentArmLength(), rig.settings.armLength, 1e-4f);
}

// Chaos Buddies batch 29 and 33: the chase camera went through thin poles and the cracks of a broken
// wall: its one ray passed beside them. A pole 5 cm thick, 12 cm off the arm, 2 m behind.
TEST(CameraRig, ThinPolesBesideTheArmStopItToo) {
    auto pole = [](const glm::vec3& from, const glm::vec3& dir, float maxD) {
        // A vertical cylinder at (0.12, *, 2.0), radius 0.025: solve in the xz plane.
        const glm::vec2 o(from.x - 0.12f, from.z - 2.0f), d(dir.x, dir.z);
        const float a = glm::dot(d, d), b = 2.0f * glm::dot(o, d), c = glm::dot(o, o) - 0.025f * 0.025f;
        const float disc = b * b - 4.0f * a * c;
        if (a < 1e-9f || disc < 0.0f) return maxD;
        const float t = (-b - std::sqrt(disc)) / (2.0f * a);
        return t >= 0.0f && t < maxD ? t : maxD;
    };
    khy::CameraRig rig;
    rig.settings.avoidWalls = true; // the old behaviour these tests are about (NeverMovesOnItsOwn: the default)
    rig.settings.shoulderOffset = 0.0f;
    rig.settings.positionLag = 0.0f;
    rig.pitch = 0.0f;
    khy::Camera cam;
    rig.settings.probeRays = 0; // one ray: it passes the pole
    rig.update(0.016f, glm::vec3(0.0f), pole, cam);
    EXPECT_NEAR(rig.currentArmLength(), rig.settings.armLength, 1e-4f);
    khy::CameraRig fan;
    fan.settings.avoidWalls = true;
    fan.settings.shoulderOffset = 0.0f;
    fan.settings.positionLag = 0.0f;
    fan.pitch = 0.0f;
    fan.update(0.016f, glm::vec3(0.0f), pole, cam);
    EXPECT_LT(cam.position.z, 2.0f - 0.05f) << "the camera stays in front of the pole";
    EXPECT_GT(fan.currentArmLength(), 1.5f) << "and only just: no pull-in to the head";
}

// camera.clear (Lua, for held shots) is the arm's own test: the same pole stops a held eye too.
TEST(CameraRig, ClearArmStopsAHeldShotAtThePoleToo) {
    auto pole = [](const glm::vec3& from, const glm::vec3& dir, float maxD) {
        const glm::vec2 o(from.x - 0.12f, from.z - 2.0f), d(dir.x, dir.z);
        const float a = glm::dot(d, d), b = 2.0f * glm::dot(o, d), c = glm::dot(o, o) - 0.025f * 0.025f;
        const float disc = b * b - 4.0f * a * c;
        if (a < 1e-9f || disc < 0.0f) return maxD;
        const float t = (-b - std::sqrt(disc)) / (2.0f * a);
        return t >= 0.0f && t < maxD ? t : maxD;
    };
    const glm::vec3 head(0.0f, 1.5f, 0.0f), back(0.0f, 0.0f, 1.0f);
    EXPECT_NEAR(khy::CameraRig::clearArm(head, back, 3.5f, 0.2f, 0, pole), 3.5f, 1e-4f) << "one ray passes the pole";
    const float d = khy::CameraRig::clearArm(head, back, 3.5f, 0.2f, 6, pole);
    EXPECT_LT(d, 2.0f - 0.05f);
    EXPECT_GT(d, 1.5f);
    EXPECT_NEAR(khy::CameraRig::clearArm(head, back, 3.5f, 0.2f, 6, nullptr), 3.5f, 1e-6f) << "no world: the wanted spot";
}

// PC b39: a C4 blast threw the player against a wall and the camera sat inside it: the
// shoulder pivot (0.45 m to the right of the head) was already past the wall, so the
// arm's rays started inside it. A wall 0.2 m to the right of the head: the camera stays left of it.
TEST(CameraRig, ThePivotStaysOnTheHeadsSideOfAWall) {
    khy::CameraRig rig;
    rig.settings.avoidWalls = true; // the old behaviour these tests are about (NeverMovesOnItsOwn: the default)
    rig.yaw = 0.0f; rig.pitch = 0.0f; // looking along -Z, right is +X
    rig.settings.positionLag = 0.0f;
    auto wallRight = [](const glm::vec3& from, const glm::vec3& dir, float maxD) {
        if (from.x < 0.2f && dir.x > 1e-4f) return std::min(maxD, (0.2f - from.x) / dir.x);
        return maxD;
    };
    khy::Camera cam;
    rig.update(0.016f, glm::vec3(0.0f), wallRight, cam);
    EXPECT_LT(cam.position.x, 0.2f) << "the camera is not inside or past the wall";
    EXPECT_LT(cam.target.x, 0.2f);
}

// CB PC MVP42: pushed against a 2 m heap of pieces at your back, the arm stayed 0.8 m long
// for 5 minutes and the view was a close-up shoulder. A wall 0.8 m behind, 2 m tall: the arm
// swings up over it and the camera ends above the wall, looking down at you, and is still
// on your side of it.
TEST(CameraRig, TheArmSwingsUpOverAWallAtYourBack) {
    khy::CameraRig rig;
    rig.settings.avoidWalls = true; // the old behaviour these tests are about (NeverMovesOnItsOwn: the default)
    rig.yaw = 0.0f; rig.pitch = -10.0f; // looking along -Z: behind is +Z
    rig.settings.positionLag = 0.0f;
    auto wallBehind = [](const glm::vec3& from, const glm::vec3& dir, float maxD) {
        if (from.z < 0.8f && dir.z > 1e-4f) {
            const float t = (0.8f - from.z) / dir.z;
            if (t < maxD && from.y + dir.y * t < 2.0f) return t;
        }
        return maxD;
    };
    khy::Camera cam;
    for (int i = 0; i < 120; ++i) rig.update(1.0f / 60.0f, glm::vec3(0.0f), wallBehind, cam);
    EXPECT_GT(cam.position.y, 2.0f) << "above the wall";
    EXPECT_GE(glm::length(cam.position - glm::vec3(0.45f, 1.5f, 0.0f)), rig.settings.armLength * rig.settings.liftBelow - 1e-3f);
    EXPECT_LT(cam.target.y, cam.position.y) << "looking down at you";
    // Clear again: the arm comes back down behind you.
    for (int i = 0; i < 120; ++i) rig.update(1.0f / 60.0f, glm::vec3(0.0f), nothing, cam);
    EXPECT_NEAR(cam.position.z, rig.settings.armLength * std::cos(glm::radians(10.0f)), 0.05f);
}

// CB PC MVP45: standing beside a wall that runs along the camera's arm (the red house on your right),
// the fan of rays round the arm met it a little way back and held the camera 0.9 m away for five
// minutes, with nothing between it and the head. A wall 5 cm right of the arm: the arm stays long.
TEST(CameraRig, AWallBesideTheArmDoesNotShortenIt) {
    khy::CameraRig rig;
    rig.settings.avoidWalls = true; // the old behaviour these tests are about (NeverMovesOnItsOwn: the default)
    rig.yaw = 0.0f; rig.pitch = -10.0f; // looking along -Z, right is +X; the pivot is 0.45 m right of the head
    rig.settings.positionLag = 0.0f;
    const float wallX = 0.45f + 0.05f;
    auto wallRight = [wallX](const glm::vec3& from, const glm::vec3& dir, float maxD) {
        if (from.x < wallX && dir.x > 1e-4f) return std::min(maxD, (wallX - from.x) / dir.x);
        return maxD;
    };
    khy::Camera cam;
    for (int i = 0; i < 60; ++i) rig.update(1.0f / 60.0f, glm::vec3(0.0f), wallRight, cam);
    EXPECT_GT(rig.currentArmLength(), rig.settings.armLength * 0.9f);
    EXPECT_LT(cam.position.x, wallX) << "still on this side of the wall";
}

// CB PC MVP45: an outer wall 4.5 m tall, 0.9 m behind you: no lift clears it, and the camera sat at
// the shoulder for five minutes. It now takes the lift with the most room: high over you, looking
// down, further away than the wall's 0.9 m would let it be level.
TEST(CameraRig, ATallWallBehindLiftsTheArmAsHighAsHelps) {
    khy::CameraRig rig;
    rig.settings.avoidWalls = true; // the old behaviour these tests are about (NeverMovesOnItsOwn: the default)
    rig.yaw = 0.0f; rig.pitch = -10.0f; // looking along -Z: behind is +Z
    rig.settings.positionLag = 0.0f;
    rig.settings.liftMaxDegrees = 50.0f; // no step clears the wall: the best one is taken
    rig.settings.swingMaxDegrees = 0.0f; // only up (SwingsRoundYouToTheSideWithRoom tests round)
    auto tallWall = [](const glm::vec3& from, const glm::vec3& dir, float maxD) {
        if (from.z < 0.9f && dir.z > 1e-4f) {
            const float t = (0.9f - from.z) / dir.z;
            if (t < maxD && from.y + dir.y * t < 4.5f) return t;
        }
        return maxD;
    };
    khy::Camera level;
    { // what it was: the level arm, 0.9 m of room
        khy::CameraRig flat = rig;
        flat.settings.liftMaxDegrees = 0.0f;
        for (int i = 0; i < 60; ++i) flat.update(1.0f / 60.0f, glm::vec3(0.0f), tallWall, level);
    }
    khy::Camera cam;
    for (int i = 0; i < 120; ++i) rig.update(1.0f / 60.0f, glm::vec3(0.0f), tallWall, cam);
    const glm::vec3 pivot(0.45f, 1.5f, 0.0f);
    EXPECT_GT(glm::length(cam.position - pivot), glm::length(level.position - pivot) * 1.25f);
    EXPECT_GT(cam.position.y, 2.5f) << "up over you";
    EXPECT_LT(cam.position.z, 0.9f) << "still in front of the wall";
    EXPECT_LT(cam.target.y, cam.position.y) << "looking down at you";
    // PC MVP47: from high up the player was cut off at the bottom edge. Your middle is near the view's centre.
    const glm::vec3 middle = glm::vec3(0.45f, 0.95f, 0.0f);
    EXPECT_GT(glm::dot(glm::normalize(cam.target - cam.position), glm::normalize(middle - cam.position)), std::cos(glm::radians(12.0f)));
    // and your feet are in view (a 60 degree view: within 30 degrees of its centre, less a margin)
    EXPECT_GT(glm::dot(glm::normalize(cam.target - cam.position), glm::normalize(glm::vec3(0.0f) - cam.position)), std::cos(glm::radians(24.0f)));
}

// Kees 2026-11-25 22:57 ("you want to see the player at all times"; the CB MVP41 match at 6 and 10 minutes:
// an outer wall at your back, rubble beside you): a wall behind too tall to lift over, open to the right
// past x = 1.2 m, and a slab over you: the arm swings round you to that side and gets its length back.
TEST(CameraRig, SwingsRoundYouToTheSideWithRoom) {
    khy::CameraRig rig;
    rig.settings.avoidWalls = true; // the old behaviour these tests are about (NeverMovesOnItsOwn: the default)
    rig.yaw = 0.0f; rig.pitch = -10.0f; // looking along -Z: behind is +Z, right is +X
    rig.settings.positionLag = 0.0f;
    auto wallBehindLeft = [](const glm::vec3& from, const glm::vec3& dir, float maxD) {
        float best = maxD;
        if (from.z < 0.9f && dir.z > 1e-4f) { // the wall at your back
            const float t = (0.9f - from.z) / dir.z;
            if (t < best && from.x + dir.x * t < 1.2f) best = t;
        }
        if (from.y < 2.4f && dir.y > 1e-4f) { // a slab leaning over you (rubble): no room up either
            const float t = (2.4f - from.y) / dir.y;
            if (t < best && from.x + dir.x * t < 1.2f) best = t;
        }
        return best;
    };
    khy::Camera cam;
    for (int i = 0; i < 180; ++i) rig.update(1.0f / 60.0f, glm::vec3(0.0f), wallBehindLeft, cam);
    const glm::vec3 pivot(0.45f, 1.5f, 0.0f);
    EXPECT_GT(glm::length(cam.position - pivot), rig.settings.armLength * rig.settings.liftBelow) << "room again";
    EXPECT_GT(cam.position.x, 1.2f) << "round to the open side";
    EXPECT_LT(wallBehindLeft(pivot, glm::normalize(cam.position - pivot), 10.0f), 10.0f + 1e-3f);
    // still looks at you: the point it looks at is near the pivot's side of the camera
    EXPECT_GT(glm::dot(glm::normalize(cam.target - cam.position), glm::normalize(pivot - cam.position)), std::cos(glm::radians(20.0f)));
}

// Kees 2026-11-25 23:21: "it should never move on its own ... make the wall invisible or draw a circle around
// the player". By default a wall right behind you leaves the arm as it is; the cutout sits at your middle.
TEST(CameraRig, NeverMovesOnItsOwn) {
    khy::CameraRig rig;
    rig.settings.avoidWalls = false;
    rig.yaw = 0.0f; rig.pitch = -10.0f;
    rig.settings.positionLag = 0.0f;
    auto wallBehind = [](const glm::vec3& from, const glm::vec3& dir, float maxD) {
        if (from.z < 0.5f && dir.z > 1e-4f) return std::min(maxD, (0.5f - from.z) / dir.z);
        return maxD;
    };
    khy::Camera free, walled;
    khy::CameraRig open = rig;
    for (int i = 0; i < 60; ++i) {
        open.update(1.0f / 60.0f, glm::vec3(0.0f), {}, free);
        rig.update(1.0f / 60.0f, glm::vec3(0.0f), wallBehind, walled);
    }
    EXPECT_NEAR(glm::length(walled.position - free.position), 0.0f, 1e-5f) << "the same place, wall or not";
    EXPECT_NEAR(rig.currentArmLength(), rig.settings.armLength, 1e-5f);
    EXPECT_EQ(rig.cutout().radius, 0.0f) << "the see-through is off unless the game turns it on (Kees 2026-11-26)";
    rig.settings.seeThrough = true;
    rig.update(1.0f / 60.0f, glm::vec3(0.0f), wallBehind, walled);
    const khy::CameraRig::Cutout c = rig.cutout();
    EXPECT_GT(c.radius, 0.0f);
    EXPECT_NEAR(c.screenShare, 0.8f, 1e-6f) << "80% of the screen";
    EXPECT_NEAR(c.outside, 0.5f, 1e-6f) << "the rest of the wall in the way half see-through (Kees 2026-11-26 12:24)";
    EXPECT_NEAR(c.point.y, 0.93f, 0.05f) << "your middle";
    rig.mode = khy::CameraRig::Mode::FirstPerson;
    rig.update(1.0f / 60.0f, glm::vec3(0.0f), wallBehind, walled);
    EXPECT_EQ(rig.cutout().radius, 0.0f) << "none in first person";
}

TEST(CameraRig, PitchIsClampedAndMovementIsHorizontal) {
    khy::CameraRig rig;
    rig.settings.avoidWalls = true; // the old behaviour these tests are about (NeverMovesOnItsOwn: the default)
    rig.addLook(90.0f, 500.0f);
    EXPECT_FLOAT_EQ(rig.pitch, rig.settings.pitchMax);
    EXPECT_NEAR(rig.forward().y, 0.0f, 1e-6f);
    EXPECT_NEAR(rig.forward().x, 1.0f, 1e-5f); // yaw 90 = +X
    EXPECT_NEAR(glm::dot(rig.forward(), rig.right()), 0.0f, 1e-5f);
}

TEST(CameraRig, CinematicPathPassesThroughKeyframes) {
    khy::CameraRig rig;
    rig.settings.avoidWalls = true; // the old behaviour these tests are about (NeverMovesOnItsOwn: the default)
    rig.mode = khy::CameraRig::Mode::Cinematic;
    rig.setCinematic({ { { 0, 1, 0 }, { 0, 0, -5 }, 0.0f }, { { 4, 1, 0 }, { 0, 0, -5 }, 2.0f }, { { 8, 3, 0 }, { 0, 0, -5 }, 4.0f } }, false);
    khy::Camera cam;
    rig.update(2.0f, glm::vec3(0.0f), nothing, cam);
    EXPECT_NEAR(cam.position.x, 4.0f, 1e-3f);
    rig.update(10.0f, glm::vec3(0.0f), nothing, cam); // past the end: holds the last key
    EXPECT_NEAR(cam.position.x, 8.0f, 1e-3f);
    EXPECT_NEAR(cam.position.y, 3.0f, 1e-3f);
}

TEST(CameraRig, LookDownFovIsOffByDefaultAndWidensOnlyInFirstPersonLookingDown) {
    khy::CameraRig rig;
    rig.settings.avoidWalls = true; // the old behaviour these tests are about (NeverMovesOnItsOwn: the default)
    rig.mode = khy::CameraRig::Mode::FirstPerson;
    khy::Camera cam;
    rig.pitch = -80.0f;
    rig.update(0.016f, glm::vec3(0), nothing, cam);
    EXPECT_NEAR(cam.fovDegrees, rig.settings.fovDegrees, 1e-4f); // off by default
    rig.settings.lookDownFov = 12.0f;
    rig.pitch = -30.0f;
    rig.update(0.016f, glm::vec3(0), nothing, cam);
    EXPECT_NEAR(cam.fovDegrees, rig.settings.fovDegrees, 1e-4f); // above the start pitch
    rig.pitch = -60.0f;
    rig.update(0.016f, glm::vec3(0), nothing, cam);
    EXPECT_GT(cam.fovDegrees, rig.settings.fovDegrees + 1.0f);
    EXPECT_LT(cam.fovDegrees, rig.settings.fovDegrees + 12.0f);
    rig.pitch = rig.settings.pitchMin;
    rig.update(0.016f, glm::vec3(0), nothing, cam);
    EXPECT_NEAR(cam.fovDegrees, rig.settings.fovDegrees + 12.0f, 1e-3f); // all of it at the limit
    rig.mode = khy::CameraRig::Mode::ThirdPerson;
    rig.update(0.016f, glm::vec3(0), nothing, cam);
    EXPECT_NEAR(cam.fovDegrees, rig.settings.fovDegrees, 1e-4f);
}

// The callers' one line (app.lighting().cutouts[player] = rig.cutout()): the rig's circle is the lighting's own type,
// and in split screen each view's block carries its own player's circle (G614), the nearest one for a view of no player.
TEST(CameraRig, ItsCutoutGoesIntoTheLightingAndEachViewGetsItsOwnPlayers) {
    static_assert(std::is_same_v<khy::CameraRig::Cutout, khy::Lighting::CameraCutout>);
    khy::Lighting lighting;
    khy::CameraRig one, two;
    khy::Camera camOne, camTwo;
    one.settings.positionLag = two.settings.positionLag = 0.0f;
    one.settings.seeThrough = two.settings.seeThrough = true; // off by default since CB MVP61: on here, so the rig has a circle to hand over
    one.update(1.0f / 60.0f, glm::vec3(0.0f), {}, camOne);
    two.update(1.0f / 60.0f, glm::vec3(20.0f, 0.0f, 0.0f), {}, camTwo);
    lighting.cutouts[0] = one.cutout();
    lighting.cutouts[1] = two.cutout();
    auto blockCutout = [&lighting](const glm::vec3& cameraAt) {
        const std::vector<uint8_t> block = khy::LightingBlock::compose(lighting, cameraAt, glm::mat4(1.0f), glm::mat4(1.0f));
        // cutout, then mistSlab, cutoutView and toon, then (G837) the 16 spot cones (LightingBlockData.h)
        constexpr size_t kCutoutFromEnd = size_t(4 + khy::Lighting::kMaxLights) * sizeof(glm::vec4);
        glm::vec4 c(0.0f);
        if (block.size() >= kCutoutFromEnd) std::memcpy(&c, block.data() + block.size() - kCutoutFromEnd, sizeof(c));
        return c;
    };
    const glm::vec4 a = blockCutout(camOne.position), b = blockCutout(camTwo.position);
    EXPECT_NEAR(a.x, one.cutout().point.x, 1e-4f) << "player one's view: player one's circle";
    EXPECT_NEAR(b.x, two.cutout().point.x, 1e-4f) << "player two's view: player two's circle";
    EXPECT_FLOAT_EQ(a.w, one.settings.cutoutRadius);
    // G614: player two walks up to player one's camera, nearer to it than player one. Nearest-wins gave player one's view
    // player two's circle; with the view's own player named, each view keeps its own.
    lighting.cutouts[1].point = camOne.position + glm::normalize(lighting.cutouts[0].point - camOne.position) * 0.5f;
    EXPECT_EQ(lighting.viewCutout(camOne.position), 1) << "no owner: the nearest, as before";
    EXPECT_EQ(lighting.viewCutout(camOne.position, 0), 0) << "player one's view: player one's own circle";
    EXPECT_EQ(lighting.viewCutout(camOne.position, 3), 1) << "an owner with no circle: the nearest";
    EXPECT_EQ(lighting.viewCutout(camOne.position, 9), 1) << "an owner past the cutouts (an online friend): the nearest";
    auto ownBlock = [&lighting](const glm::vec3& cameraAt, int own) {
        const std::vector<uint8_t> block = khy::LightingBlock::compose(lighting, cameraAt, glm::mat4(1.0f), glm::mat4(1.0f), nullptr, 0, {}, 0.0f,
                                                                       nullptr, nullptr, nullptr, nullptr, own);
        glm::vec4 c(0.0f);
        std::memcpy(&c, block.data() + block.size() - size_t(4 + khy::Lighting::kMaxLights) * sizeof(glm::vec4), sizeof(c)); // past the spot cones (G837)
        return c;
    };
    EXPECT_NEAR(ownBlock(camOne.position, 0).x, lighting.cutouts[0].point.x, 1e-4f) << "the block carries the view's own player's circle";
    EXPECT_NEAR(ownBlock(camOne.position, -1).x, lighting.cutouts[1].point.x, 1e-4f);
    lighting.cutouts = {};
    EXPECT_EQ(blockCutout(camOne.position).w, 0.0f) << "cleared (Application does it before each frame's update): no circle";
}

// Aiming (TASKS 1.41): held, the arm comes in to aimArmLength and the view narrows, eased; let go, it goes back.
TEST(CameraRig, AimingBringsTheArmInAndNarrowsTheView) {
    khy::CameraRig rig;
    rig.mode = khy::CameraRig::Mode::ThirdPerson;
    khy::Camera cam;
    const glm::vec3 feet(0.0f);
    for (int i = 0; i < 60; ++i) rig.update(1.0f / 60.0f, feet, nullptr, cam);
    const float far = glm::length(cam.position - feet), fov = cam.fovDegrees;
    rig.aiming = true;
    rig.update(1.0f / 60.0f, feet, nullptr, cam);
    EXPECT_GT(rig.aimAmount(), 0.0f);
    EXPECT_LT(rig.aimAmount(), 0.5f) << "eased in, not at once";
    for (int i = 0; i < 60; ++i) rig.update(1.0f / 60.0f, feet, nullptr, cam);
    EXPECT_FLOAT_EQ(rig.aimAmount(), 1.0f);
    EXPECT_LT(glm::length(cam.position - feet), far - 1.0f) << "the arm came in";
    EXPECT_NEAR(cam.fovDegrees, fov - rig.settings.aimFovLess, 1e-3f);
    rig.aiming = false;
    for (int i = 0; i < 60; ++i) rig.update(1.0f / 60.0f, feet, nullptr, cam);
    EXPECT_FLOAT_EQ(rig.aimAmount(), 0.0f);
    EXPECT_NEAR(glm::length(cam.position - feet), far, 0.05f) << "and went back";
    EXPECT_NEAR(cam.fovDegrees, fov, 1e-3f);
}

// Kees 2026-11-26: the see-through hides only what is on its layers. showThroughWalls hands the game's layers to the
// lighting (Lighting::seeThroughLayers) while it is on, and none while it is off or in first person.
TEST(CameraRig, SeeThroughHandsOnItsLayersOnlyWhileOn) {
    khy::Lighting lighting;
    khy::CameraRig rig;
    rig.settings.positionLag = 0.0f;
    rig.settings.seeThroughLayers = 2u; // "Walls"
    khy::Camera cam;
    rig.update(1.0f / 60.0f, glm::vec3(0.0f), {}, cam);
    khy::showThroughWalls(lighting, 0, rig);
    EXPECT_EQ(lighting.seeThroughLayers, 0u) << "off by default: nothing may be hidden";
    rig.settings.seeThrough = true;
    rig.update(1.0f / 60.0f, glm::vec3(0.0f), {}, cam);
    khy::showThroughWalls(lighting, 0, rig);
    EXPECT_EQ(lighting.seeThroughLayers, 2u);
    EXPECT_GT(lighting.cutouts[0].radius, 0.0f);
    rig.mode = khy::CameraRig::Mode::FirstPerson;
    rig.update(1.0f / 60.0f, glm::vec3(0.0f), {}, cam);
    khy::showThroughWalls(lighting, 0, rig);
    EXPECT_EQ(lighting.seeThroughLayers, 0u) << "first person: none";
}

// Kees 2026-11-30 (stairs): the capsule climbs a flight in bursts; the third person camera's height follows a
// critically damped spring, so a step-up is one smooth rise (no jump, no overshoot) and a long fall stays in view.
TEST(CameraRig, HeightFollowsStepsSmoothlyWithoutOvershoot) {
    khy::CameraRig rig;
    rig.settings.shoulderOffset = 0.0f;
    rig.pitch = 0.0f;
    khy::Camera cam;
    const float dt = 1.0f / 60.0f;
    rig.update(dt, glm::vec3(0.0f), nothing, cam);
    const float start = cam.position.y;
    // Nine 20 cm step-ups, one every 15 frames (a run up a flight at 1.6 m/s).
    float lastRise = 0.0f, biggestFrame = 0.0f, biggestChange = 0.0f, last = start, lastStep = 0.0f;
    for (int f = 1; f <= 135; ++f) {
        const float feet = 0.2f * static_cast<float>(f / 15);
        rig.update(dt, glm::vec3(0.0f, feet, 0.0f), nothing, cam);
        const float rise = cam.position.y - last;
        biggestFrame = std::max(biggestFrame, rise);
        if (f > 1) biggestChange = std::max(biggestChange, std::abs(rise - lastStep));
        EXPECT_GE(rise, -1e-5f) << "frame " << f; // never goes back down on the way up
        lastStep = rise;
        last = cam.position.y;
        lastRise = feet;
    }
    EXPECT_LT(biggestFrame, 0.05f);   // a 20 cm step never shows as more than 5 cm in a frame
    EXPECT_LT(biggestChange, 0.03f);  // and its speed changes gently (no jerk)
    for (int f = 0; f < 120; ++f) rig.update(dt, glm::vec3(0.0f, lastRise, 0.0f), nothing, cam);
    EXPECT_NEAR(cam.position.y - start, lastRise, 1e-3f); // settles exactly, no overshoot left
    // A 6 m drop in one frame: the camera trails at most verticalMaxTrail.
    rig.update(dt, glm::vec3(0.0f, lastRise - 6.0f, 0.0f), nothing, cam);
    EXPECT_LE(cam.position.y - start - (lastRise - 6.0f), rig.settings.verticalMaxTrail + 1e-4f);
}
