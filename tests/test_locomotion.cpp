#include "khy/Locomotion.h"
#include "khy/SceneLoader.h"

#include <gtest/gtest.h>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace {

using khy::Locomotion;
using khy::RigidWorld;

constexpr float kDt = 1.0f / 60.0f;

struct Course {
    RigidWorld world;
    RigidWorld::CharacterId player = 0;
    Course() : world(settings()) {
        box({ 0, -0.5f, 0 }, { 50, 0.5f, 50 }); // floor
    }
    static RigidWorld::Settings settings() {
        RigidWorld::Settings s;
        s.threads = 0;
        return s;
    }
    void box(glm::vec3 center, glm::vec3 half) {
        RigidWorld::BodyDesc d;
        d.motion = RigidWorld::Motion::Static;
        d.halfExtents = half;
        d.position = center;
        world.add(d);
    }
    void spawn(glm::vec3 feet) {
        RigidWorld::CharacterDesc cd;
        cd.position = feet;
        player = world.addCharacter(cd);
        for (int i = 0; i < 10; ++i) world.step(kDt); // settle on the floor
    }
    // Runs `seconds` of frames with the same input (goUp only on the first).
    void run(Locomotion& loco, Locomotion::Input in, float seconds) {
        const int frames = static_cast<int>(std::lround(seconds / kDt));
        for (int i = 0; i < frames; ++i) {
            loco.update(in, kDt);
            world.step(kDt);
            in.goUp = false;
        }
    }
    glm::vec3 feet() const { return world.characterPosition(player); }
};

Locomotion::Input forward(bool fast = false) {
    Locomotion::Input in;
    in.move = glm::vec3(0, 0, -1);
    in.fast = fast;
    return in;
}

} // namespace

TEST(Locomotion, LeapParabolaHitsBothEndsAndPeaksAtTheOvershoot) {
    for (float yl : { 0.0f, 0.8f, -1.0f }) {
        const float xl = 3.0f, h = std::max(0.6f, 0.4f - yl); // peak above the start
        glm::vec2 ab = Locomotion::leapParabola(xl, yl, h);
        EXPECT_LT(ab.x, 0.0f);
        EXPECT_NEAR(ab.x * xl * xl + ab.y * xl, yl, 1e-3f);
        const float px = -ab.y / (2.0f * ab.x);
        EXPECT_GT(px, 0.0f);
        EXPECT_LT(px, xl);
        EXPECT_NEAR(ab.x * px * px + ab.y * px, yl + h, 1e-3f);
    }
}

TEST(Locomotion, AngleBetweenWraps) {
    EXPECT_NEAR(Locomotion::angleBetween(170.0f, -170.0f), 20.0f, 1e-4f);
    EXPECT_NEAR(Locomotion::angleBetween(-170.0f, 170.0f), -20.0f, 1e-4f);
    EXPECT_NEAR(Locomotion::angleBetween(0.0f, 180.0f), 180.0f, 1e-4f);
}

TEST(Locomotion, AwarenessClassifiesVaultClimbAndWall) {
    Course c;
    c.box({ 0, 0.5f, -1.0f }, { 2.0f, 0.5f, 0.15f });   // 1 m fence, 0.3 m thick, face at z = -0.85
    c.box({ 6, 0.75f, -2.0f }, { 1.0f, 0.75f, 1.5f });  // 1.5 m block, face at z = -0.5
    c.box({ -6, 1.5f, -1.0f }, { 1.0f, 1.5f, 0.3f });   // 3 m wall
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    const auto& s = loco.settings();
    Locomotion::Obstacle fence = loco.probe({ 0, 0, -1 }, s.walkSensor);
    EXPECT_EQ(fence.kind, Locomotion::Obstacle::Kind::Vault);
    EXPECT_NEAR(fence.height, 1.0f, 0.05f);
    EXPECT_NEAR(fence.depth, 0.3f, 0.12f);
    EXPECT_NEAR(fence.normal.z, 1.0f, 1e-3f);
    EXPECT_LT(fence.target.z, -1.2f); // lands behind it

    c.world.teleportCharacter(c.player, { 6, 0.01f, 0 });
    Locomotion::Obstacle block = loco.probe({ 0, 0, -1 }, s.walkSensor);
    EXPECT_EQ(block.kind, Locomotion::Obstacle::Kind::Climb);
    EXPECT_NEAR(block.target.y, 1.5f, 0.05f);

    c.world.teleportCharacter(c.player, { -6, 0.01f, 0 });
    EXPECT_EQ(loco.probe({ 0, 0, -1 }, s.sprintSensor).kind, Locomotion::Obstacle::Kind::None);
    // Nothing in the other direction.
    EXPECT_EQ(loco.probe({ 0, 0, 1 }, s.sprintSensor).kind, Locomotion::Obstacle::Kind::None);
}

TEST(Locomotion, RunningVaultLandsOnTheOtherSideAndKeepsMomentum) {
    Course c;
    c.box({ 0, 0.5f, -3.0f }, { 3.0f, 0.5f, 0.15f }); // fence
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    // Run up to it; press "go up" once the sensor sees it (as a player would).
    for (int i = 0; i < 120 && loco.probe({ 0, 0, -1 }, loco.settings().walkSensor).kind != Locomotion::Obstacle::Kind::Vault; ++i) {
        loco.update(forward(), kDt);
        c.world.step(kDt);
    }
    ASSERT_EQ(loco.state(), Locomotion::State::Ground);
    ASSERT_GT(loco.groundSpeed(), 3.0f);
    Locomotion::Input go = forward();
    go.goUp = true;
    loco.update(go, kDt);
    c.world.step(kDt);
    ASSERT_EQ(loco.state(), Locomotion::State::Vault);
    float maxY = 0.0f;
    for (int i = 0; i < 120 && loco.state() == Locomotion::State::Vault; ++i) {
        loco.update(forward(), kDt);
        c.world.step(kDt);
        maxY = std::max(maxY, c.feet().y);
    }
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_LT(c.feet().z, -3.4f);
    EXPECT_GT(maxY, 0.85f); // went over, not through
    EXPECT_NEAR(c.feet().y, 0.0f, 0.05f);
    c.run(loco, forward(), 0.2f);
    EXPECT_GT(loco.groundSpeed(), 2.0f); // still running
}

TEST(Locomotion, ClimbsOntoAChestHighBlock) {
    Course c;
    c.box({ 0, 0.75f, -2.5f }, { 2.0f, 0.75f, 1.5f }); // 1.5 m block, face at z = -1
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    Locomotion::Input go = forward();
    go.move *= 0.3f; // walk up slowly
    c.run(loco, go, 1.2f);
    go.goUp = true;
    c.run(loco, go, 0.05f);
    ASSERT_EQ(loco.state(), Locomotion::State::Climb);
    c.run(loco, Locomotion::Input{}, 1.5f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 1.5f, 0.06f);
    EXPECT_LT(c.feet().z, -1.2f);
}

// Chaos Buddies 2026-11-26 (b62 c4throw film): walking into the knee-high wall left under a blast hole stopped the
// player for good. Auto vault (off by default) takes a low one without "go up"; a taller one still needs the press.
namespace {
float walkInto(float wallTop, float autoVault, float seconds = 3.0f, bool crouched = false) {
    Course c;
    c.box({ 0, wallTop / 2, -2.0f }, { 2.0f, wallTop / 2, 0.12f }); // a thin wall, its face at z = -1.88
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    loco.settings().autoVaultHeight = autoVault;
    Locomotion::Input in = forward();
    in.crouch = crouched;
    c.run(loco, in, seconds);
    return c.feet().z;
}
} // namespace

TEST(Locomotion, KneeHighWallStopsAWalkWithoutAutoVault) {
    EXPECT_GT(walkInto(0.6f, 0.0f), -1.9f);
}

TEST(Locomotion, AutoVaultTakesAKneeHighWall) {
    EXPECT_LT(walkInto(0.6f, 1.0f), -2.5f);
    EXPECT_LT(walkInto(0.43f, 1.0f), -2.5f); // just over a step
    EXPECT_LT(walkInto(0.6f, 1.0f, 3.0f, true), -2.5f); // crouched by the game under a low ceiling (the walk thread)
}

TEST(Locomotion, AutoVaultLeavesATallerWallToThePress) {
    EXPECT_GT(walkInto(1.25f, 1.0f), -1.9f);
}

TEST(Locomotion, TooTallWallIsJustAJump) {
    Course c;
    c.box({ 0, 1.5f, -1.0f }, { 2.0f, 1.5f, 0.3f });
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    Locomotion::Input go;
    go.goUp = true;
    loco.update(go, kDt);
    EXPECT_TRUE(loco.jumped());
    EXPECT_EQ(loco.state(), Locomotion::State::Air);
}

// A screen faster than the physics: most frames have no physics step.
// The jump asked for on one frame must survive the next frame's input
// (which no longer carries it) until a step takes it.
TEST(Locomotion, JumpSurvivesFramesWithoutAPhysicsStep) {
    Course c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    Locomotion::Input go;
    go.goUp = true;
    const float frame = 1.0f / 240.0f;
    loco.update(go, frame);
    ASSERT_TRUE(loco.jumped());
    loco.update(Locomotion::Input{}, frame); // no step in between
    loco.update(Locomotion::Input{}, frame);
    c.world.step(kDt);
    EXPECT_GT(c.world.characterVelocity(c.player).y, 3.0f);
    float peak = 0.0f;
    for (int i = 0; i < 60; ++i) {
        loco.update(Locomotion::Input{}, kDt);
        c.world.step(kDt);
        peak = std::max(peak, c.feet().y);
    }
    EXPECT_GT(peak, 1.0f);
}

// Coyote time: just off an edge (no ground under the capsule any more), a
// jump still goes up.
TEST(Locomotion, CoyoteJumpGoesUp) {
    Course c;
    c.box({ 0, 1.0f, 0 }, { 1.0f, 1.0f, 1.0f }); // a 2 m block, top at y = 2
    c.spawn({ 0, 2.01f, -0.6f });
    Locomotion loco(c.world, c.player);
    // Run off its -Z edge, then jump the moment it starts to fall.
    Locomotion::Input in = forward();
    bool off = false;
    for (int i = 0; i < 120 && !off; ++i) {
        loco.update(in, kDt);
        c.world.step(kDt);
        off = !c.world.characterOnGround(c.player) && c.feet().y < 2.0f;
    }
    ASSERT_TRUE(off);
    in.goUp = true;
    loco.update(in, kDt);
    ASSERT_TRUE(loco.jumped());
    c.world.step(kDt);
    EXPECT_GT(c.world.characterVelocity(c.player).y, 3.0f);
}

// No bunny hop: straight back up after landing, each jump is smaller; a
// moment on the ground gives a full one again.
TEST(Locomotion, RepeatJumpsGoLessHigh) {
    Course c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    auto hop = [&](float waitAfter) {
        Locomotion::Input go;
        go.goUp = true;
        float peak = c.feet().y;
        loco.update(go, kDt);
        c.world.step(kDt);
        for (int i = 0; i < 120 && loco.state() != Locomotion::State::Ground; ++i) {
            loco.update(Locomotion::Input{}, kDt);
            c.world.step(kDt);
            peak = std::max(peak, c.feet().y);
        }
        c.run(loco, Locomotion::Input{}, waitAfter);
        return peak;
    };
    const float first = hop(0.0f);
    const float second = hop(0.0f);
    const float third = hop(0.6f);
    const float rested = hop(0.0f);
    EXPECT_GT(first, 1.0f);
    EXPECT_LT(second, first * 0.85f);
    EXPECT_LT(third, second);
    EXPECT_GT(third, first * 0.3f); // still a jump
    EXPECT_NEAR(rested, first, 0.05f);
}

TEST(Locomotion, TurnsAtALimitedRateAndSlowsInSharpTurns) {
    Course c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    Locomotion::Input right;
    right.move = glm::vec3(1, 0, 0);
    c.run(loco, right, 1.0f);
    ASSERT_GT(loco.groundSpeed(), 3.0f);
    // Reverse: the velocity must not flip in one frame.
    Locomotion::Input left;
    left.move = glm::vec3(-1, 0, 0);
    c.run(loco, left, 2 * kDt);
    glm::vec3 v = c.world.characterVelocity(c.player);
    EXPECT_GT(v.x, 0.0f);
    // Mid turn, it's slower than a straight run.
    c.run(loco, left, 0.12f);
    EXPECT_LT(loco.groundSpeed(), loco.settings().runSpeed * 0.8f);
    // And it gets there.
    c.run(loco, left, 1.0f);
    v = c.world.characterVelocity(c.player);
    EXPECT_LT(v.x, -3.0f);
    EXPECT_NEAR(loco.facing().x, -1.0f, 0.02f);
}

TEST(Locomotion, ReversalKeepsItsTurningSide) {
    Course c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    c.run(loco, forward(), 1.0f);
    // Exactly backwards, with the input wobbling across 180 degrees.
    float firstSide = 0.0f;
    for (int i = 0; i < 12; ++i) {
        Locomotion::Input back;
        back.move = glm::vec3((i % 2 ? 0.02f : -0.02f), 0, 1);
        loco.update(back, kDt);
        c.world.step(kDt);
        const float side = loco.facing().x;
        if (i == 3) firstSide = side;
        if (i > 3 && std::abs(firstSide) > 0.05f) {
            EXPECT_GT(side * firstSide, 0.0f) << "flipped sides at frame " << i;
        }
    }
}

TEST(Locomotion, AirControlIsASmallCorrection) {
    Course c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    Locomotion::Input up;
    up.goUp = true;
    c.run(loco, up, kDt);
    ASSERT_EQ(loco.state(), Locomotion::State::Air);
    c.run(loco, forward(), 0.5f);
    const glm::vec3 v = c.world.characterVelocity(c.player);
    EXPECT_LE(glm::length(glm::vec2(v.x, v.z)), loco.settings().airSpeedMin + 0.05f);
    EXPECT_GT(-v.z, 0.5f); // but it did steer
}

TEST(Locomotion, SmallDropStaysOnTheGroundBigDropFalls) {
    Course c;
    c.box({ 0, 0.1f, 0 }, { 1.0f, 0.1f, 1.0f });      // 0.2 m kerb
    c.box({ 10, 1.0f, 0 }, { 1.0f, 1.0f, 1.0f });     // 2 m ledge
    c.spawn({ 0, 0.21f, 0 });
    Locomotion loco(c.world, c.player);
    bool wasInAir = false;
    for (int i = 0; i < 60; ++i) {
        loco.update(forward(), kDt);
        c.world.step(kDt);
        wasInAir |= loco.state() == Locomotion::State::Air;
    }
    EXPECT_FALSE(wasInAir);
    EXPECT_LT(c.feet().z, -1.5f);

    c.world.teleportCharacter(c.player, { 10, 2.01f, 0 });
    for (int i = 0; i < 5; ++i) c.world.step(kDt);
    for (int i = 0; i < 60; ++i) {
        loco.update(forward(), kDt);
        c.world.step(kDt);
        wasInAir |= loco.state() == Locomotion::State::Air;
    }
    EXPECT_TRUE(wasInAir);
}

TEST(Locomotion, BufferedJumpFiresOnLanding) {
    Course c;
    c.spawn({ 0, 1.0f, 0 }); // lands after a short drop
    Locomotion loco(c.world, c.player);
    // Falling: wait until just above the floor, then press.
    for (int i = 0; i < 60 && c.feet().y > 0.25f; ++i) {
        loco.update(Locomotion::Input{}, kDt);
        c.world.step(kDt);
    }
    Locomotion::Input up;
    up.goUp = true;
    bool jumped = false;
    loco.update(up, kDt);
    c.world.step(kDt);
    jumped |= loco.jumped();
    for (int i = 0; i < 20 && !jumped; ++i) {
        loco.update(Locomotion::Input{}, kDt);
        c.world.step(kDt);
        jumped |= loco.jumped();
    }
    EXPECT_TRUE(jumped);
}

// khy_demo's parkour lane end to end, at 60 fps and at a slow 15 fps:
// vault the fence and the low wall, climb the block, drop off, sprint and
// climb the 2.1 m ledge. "Go up" is pressed whenever the sensors see
// something, as the demo's autopilot does.
TEST(Locomotion, ParkourLaneEndToEnd) {
    Course c;
    c.box({ 0, 0.005f, 17.0f }, { 2.6f, 0.005f, 11.5f });
    c.box({ 0, 0.5f, 24.0f }, { 2.5f, 0.5f, 0.15f });
    c.box({ 0, 0.3f, 20.5f }, { 2.5f, 0.3f, 0.25f });
    c.box({ 0, 0.75f, 16.0f }, { 2.5f, 0.75f, 1.2f });
    c.box({ 0, 1.05f, 9.5f }, { 2.5f, 1.05f, 1.5f });
    c.spawn({ 0, 0.05f, 28.0f });
    Locomotion loco(c.world, c.player);
    for (float dt : { 1.0f / 60.0f, 1.0f / 15.0f }) {
        loco.teleport({ 0, 0.05f, 28.0f });
        int vaults = 0, climbs = 0;
        Locomotion::State last = loco.state();
        for (int i = 0; i < int(20 / dt) && c.feet().z > 8.5f; ++i) {
            Locomotion::Input in = forward();
            in.fast = c.feet().z < 14.8f;
            const auto& ls = loco.settings();
            in.goUp = loco.state() == Locomotion::State::Ground &&
                      loco.probe(in.move, in.fast ? ls.sprintSensor : ls.walkSensor).kind != Locomotion::Obstacle::Kind::None;
            loco.update(in, dt);
            c.world.step(dt);
            if (loco.state() != last) {
                vaults += loco.state() == Locomotion::State::Vault;
                climbs += loco.state() == Locomotion::State::Climb;
                last = loco.state();
            }
        }
        EXPECT_EQ(vaults, 2) << "dt " << dt;
        EXPECT_EQ(climbs, 2) << "dt " << dt;
        EXPECT_LE(c.feet().z, 8.5f) << "dt " << dt;
        EXPECT_NEAR(c.feet().y, 2.1f, 0.1f) << "dt " << dt; // on top of the ledge
    }
}

// The shipped Synty scenes, run end to end by a sprinting autopilot that
// presses "go up" whenever the sprint sensor sees something. Needs the
// packs in assets/synty/ (never committed), so CI skips it.
namespace {
struct TrailRun {
    int vaults = 0, climbs = 0;
    glm::vec3 end{0.0f};
};

khy::SceneFile loadTrailScene(const char* name) {
    namespace fs = std::filesystem;
    return khy::SceneFile::load((fs::path(KHY_SOURCE_DIR) / "assets" / "scenes" / (std::string(name) + ".scene.json")).string());
}

TrailRun runTrail(const khy::SceneFile& sc, const char* name, float stopZ) {
    namespace fs = std::filesystem;
    TrailRun out;
    khy::AssetCatalog cat = khy::AssetCatalog::scan((fs::path(KHY_SOURCE_DIR) / "assets/synty").string());
    RigidWorld::Settings st;
    st.threads = 0;
    RigidWorld world(st);
    khy::LoadedScene ls = khy::loadSceneCollision(sc, cat, world);
    EXPECT_TRUE(ls.missing.empty()) << name << ": " << ls.missing.size() << " assets not found";
    RigidWorld::CharacterDesc cd;
    cd.position = sc.spawn;
    auto id = world.addCharacter(cd);
    Locomotion loco(world, id);
    const float dt = 1.0f / 60.0f;
    Locomotion::State last = loco.state();
    for (int i = 0; i < 60 * 20; ++i) {
        Locomotion::Input in = forward(true);
        in.goUp = loco.state() == Locomotion::State::Ground &&
                  loco.probe(in.move, loco.settings().sprintSensor).kind != Locomotion::Obstacle::Kind::None;
        loco.update(in, dt);
        world.step(dt);
        if (loco.state() != last) {
            last = loco.state();
            if (last == Locomotion::State::Vault) ++out.vaults;
            if (last == Locomotion::State::Climb) ++out.climbs;
        }
        out.end = world.characterPosition(id);
        if (out.end.z < stopZ) break;
    }
    return out;
}

TrailRun runTrail(const char* name, float stopZ) { return runTrail(loadTrailScene(name), name, stopZ); }

bool haveSyntyPacks() {
    return std::filesystem::exists(std::filesystem::path(KHY_SOURCE_DIR) / "assets/synty/POLYGON_Nature_Source_Files") &&
           std::filesystem::exists(std::filesystem::path(KHY_SOURCE_DIR) / "assets/synty/PolygonTown_Source_Files");
}
} // namespace

TEST(SceneTrails, ForestTrail) {
    if (!haveSyntyPacks()) GTEST_SKIP() << "Synty packs not in assets/synty/";
    // Pillar, stone wall, stump and fence are vaults; the rock shelf is a
    // climb; the log is small enough to step over.
    TrailRun r = runTrail("forest_trail", -14.0f);
    EXPECT_EQ(r.vaults, 4);
    EXPECT_EQ(r.climbs, 1);
    EXPECT_LT(r.end.z, -14.0f);
}

TEST(SceneTrails, TownBlockFence) {
    if (!haveSyntyPacks()) GTEST_SKIP() << "Synty packs not in assets/synty/";
    // Straight at the seam between two picket-fence panels.
    TrailRun r = runTrail("town_block", 0.0f);
    EXPECT_EQ(r.vaults, 1);
    EXPECT_LT(r.end.z, 0.0f);
}
// A level saved again (what the sandbox editor does: load, edit, save)
// plays the same: same fence, same single vault.
TEST(SceneTrails, TownBlockAfterASaveRoundTrip) {
    if (!haveSyntyPacks()) GTEST_SKIP() << "Synty packs not in assets/synty/";
    const khy::SceneFile resaved = khy::SceneFile::parse(loadTrailScene("town_block").toJson(), "resaved");
    TrailRun r = runTrail(resaved, "town_block (resaved)", 0.0f);
    EXPECT_EQ(r.vaults, 1);
    EXPECT_LT(r.end.z, 0.0f);
}

// Falling onto a ramp: the feet slide sideways on landing while the
// velocity points straight down. Once, that direction was normalized
// from zero and the character's position became NaN (showcase ramp).
TEST(Locomotion, LandingOnARampStaysFinite) {
    Course c;
    RigidWorld::BodyDesc d;
    d.motion = RigidWorld::Motion::Static;
    d.halfExtents = { 2.2f, 0.12f, 1.8f };
    d.position = { -3.2f, 0.95f, -7.0f };
    d.rotation = glm::angleAxis(glm::radians(-24.0f), glm::vec3(0, 0, 1));
    c.world.add(d);
    RigidWorld::CharacterDesc cd;
    cd.position = { -3.0f, 1.5f, -7.0f };
    c.player = c.world.addCharacter(cd);
    Locomotion loco(c.world, c.player);
    bool landed = false;
    glm::vec3 settled(0.0f);
    for (int i = 0; i < 240; ++i) {
        loco.update(Locomotion::Input{}, kDt);
        c.world.step(kDt);
        landed |= loco.landed();
        const glm::vec3 f = c.feet();
        ASSERT_TRUE(std::isfinite(f.x) && std::isfinite(f.y) && std::isfinite(f.z)) << "frame " << i;
        if (i == 60) settled = f;
    }
    EXPECT_TRUE(landed);
    // Then it stands still on the (walkable) ramp instead of creeping down.
    EXPECT_NEAR(c.feet().x, settled.x, 0.01f);
    EXPECT_NEAR(c.feet().y, settled.y, 0.01f);
}

// The demo runs physics at a fixed 60 Hz (fixedUpdate) and Locomotion once
// per rendered frame (update). At 144 fps most frames have no physics step,
// so the feet hadn't moved and the measured speed read 0 (idle), then 2.4x
// on the frame that did step: the animation flashed between idle and walk.
// A jittery ~60 fps (0, 1 or 2 steps a frame) did the same.
namespace {

struct FrameResult {
    float minSpeed = 1e9f, maxSpeed = 0.0f, distance = 0.0f;
};

// Walks forward for 3 s of rendered frames of `frameDt(i)` seconds, with
// physics on a 60 Hz accumulator exactly like Application::run.
template <class FrameDt>
FrameResult walkWithFixedPhysics(Locomotion::Input in, FrameDt frameDt) {
    Course c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    FrameResult r;
    float accumulator = 0.0f, t = 0.0f;
    glm::vec3 start{};
    for (int i = 0; t < 3.0f; ++i) {
        const float dt = frameDt(i);
        t += dt;
        accumulator += dt;
        while (accumulator >= kDt) {
            c.world.step(kDt);
            accumulator -= kDt;
        }
        loco.update(in, dt);
        if (t < 1.0f) { start = c.feet(); continue; } // up to speed first
        r.minSpeed = std::min(r.minSpeed, loco.groundSpeed());
        r.maxSpeed = std::max(r.maxSpeed, loco.groundSpeed());
    }
    r.distance = glm::length(glm::vec2(c.feet().x - start.x, c.feet().z - start.z));
    return r;
}

} // namespace

TEST(Locomotion, MeasuredSpeedIsSteadyWhenFramesOutpacePhysics) {
    Locomotion::Input walk = forward();
    walk.slow = true;
    const float v = Locomotion::Settings{}.walkSpeed;
    const FrameResult r = walkWithFixedPhysics(walk, [](int) { return 1.0f / 144.0f; });
    EXPECT_GT(r.minSpeed, v * 0.9f) << "read as standing still between physics steps";
    EXPECT_LT(r.maxSpeed, v * 1.1f);
    EXPECT_NEAR(r.distance, v * 2.0f, v * 2.0f * 0.1f) << "commanded speed was held back";
}

TEST(Locomotion, MeasuredSpeedIsSteadyWithJitteryFrames) {
    const float v = Locomotion::Settings{}.runSpeed;
    // Around 60 fps, but frames land on either side of the physics tick.
    const FrameResult r = walkWithFixedPhysics(forward(), [](int i) { return (i % 3 == 0 ? 0.6f : 1.2f) / 60.0f; });
    EXPECT_GT(r.minSpeed, v * 0.9f);
    EXPECT_LT(r.maxSpeed, v * 1.1f);
    EXPECT_NEAR(r.distance, v * 2.0f, v * 2.0f * 0.1f);
}

// Ledge hang (*Ledge actions*): a 3 m wall, 6 m wide. Jumping at it while
// steering in (not holding "go up") catches the top and hangs.
namespace {
struct HangCourse : Course {
    HangCourse() { box({ 0, 1.5f, -2.0f }, { 3.0f, 1.5f, 0.5f }); } // face at z = -1.5, top at 3.0
};
void jumpToHang(HangCourse& c, Locomotion& loco) {
    Locomotion::Input in = forward();
    in.goUp = true;
    c.run(loco, in, 1.2f);
}
Locomotion::Input sideways(float x) {
    Locomotion::Input in;
    in.move = glm::vec3(x, 0, 0);
    return in;
}
} // namespace

TEST(Locomotion, JumpAtAHighWallHangsFromTheTop) {
    HangCourse c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    jumpToHang(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang) << "feet " << c.feet().y << " grabbed height " << loco.lastObstacle().height << " progress " << loco.traversalProgress();
    EXPECT_NEAR(c.feet().y, 3.0f - loco.settings().hangReach, 0.05f);
    EXPECT_NEAR(c.feet().z, -1.5f + loco.settings().radius + 0.05f, 0.05f);
    EXPECT_NEAR(loco.hangEdge().y, 3.0f, 0.02f);
    // It stays there with no input.
    c.run(loco, Locomotion::Input{}, 2.0f);
    EXPECT_EQ(loco.state(), Locomotion::State::Hang);
    EXPECT_NEAR(c.feet().y, 3.0f - loco.settings().hangReach, 0.05f);
}

// Along the edge, then around the wall's outside corner onto its side
// face, still holding the same input.
TEST(Locomotion, ShimmyAlongTheEdgeAndAroundTheCorner) {
    HangCourse c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    jumpToHang(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    c.run(loco, sideways(1.0f), 1.0f); // facing -Z, +X is the character's right
    EXPECT_NEAR(c.feet().x, loco.settings().shimmySpeed * 1.0f, 0.15f);
    EXPECT_GT(loco.shimmySpeed(), 0.5f);
    c.run(loco, sideways(1.0f), 4.0f); // past the end of the 6 m wall
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    const float r = loco.settings().radius;
    EXPECT_NEAR(c.feet().x, 3.0f + r + 0.05f, 0.05f); // on the side face (x = 3)
    EXPECT_LT(c.feet().z, -1.5f);
    EXPECT_NEAR(loco.facing().x, -1.0f, 0.05f);
    EXPECT_NEAR(c.feet().y, 3.0f - loco.settings().hangReach, 0.05f);
    c.run(loco, sideways(1.0f), 3.0f); // keeps going along the side face to its far end
    EXPECT_EQ(loco.state(), Locomotion::State::Hang);
    EXPECT_GT(c.feet().x, 3.0f);
}

// Where the top steps up (a taller block continues the wall) the ledge
// ends: the character stops instead of shimmying into it.
TEST(Locomotion, ShimmyStopsWhereTheTopStepsUp) {
    HangCourse c;
    c.box({ 4.5f, 2.0f, -2.0f }, { 1.5f, 2.0f, 0.5f }); // 4 m tall, x 3..6
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    jumpToHang(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    c.run(loco, sideways(1.0f), 5.0f);
    EXPECT_EQ(loco.state(), Locomotion::State::Hang);
    EXPECT_GT(c.feet().x, 2.5f);
    EXPECT_LT(c.feet().x, 3.05f);
    EXPECT_NEAR(loco.facing().z, -1.0f, 0.05f);
    c.run(loco, sideways(-1.0f), 1.0f); // and back
    EXPECT_LT(c.feet().x, 2.2f);
}

// An L of two 3 m walls: shimmying into the inside corner turns onto the
// wall ahead.
TEST(Locomotion, ShimmyIntoAnInsideCorner) {
    HangCourse c;
    c.box({ 2.5f, 1.5f, 0.0f }, { 0.5f, 1.5f, 1.5f }); // face at x = 2, z -1.5..1.5
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    jumpToHang(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    c.run(loco, sideways(1.0f), 3.0f);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    const float r = loco.settings().radius;
    EXPECT_NEAR(c.feet().x, 2.0f - r - 0.05f, 0.05f);
    EXPECT_NEAR(loco.facing().x, 1.0f, 0.05f);
    EXPECT_GT(c.feet().z, -1.5f + r); // along the new wall, away from the corner
}

// "Go up" while pushing away from the wall jumps back off it.
TEST(Locomotion, JumpBackOffAHang) {
    HangCourse c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    jumpToHang(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    Locomotion::Input away;
    away.move = glm::vec3(0, 0, 1);
    away.goUp = true;
    c.run(loco, away, 0.05f);
    EXPECT_EQ(loco.state(), Locomotion::State::Air);
    EXPECT_TRUE(loco.facing().z > 0.9f);
    away.goUp = false;
    c.run(loco, away, 2.0f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_GT(c.feet().z, 0.3f); // well away from the wall
}

TEST(Locomotion, ClimbUpFromAHang) {
    HangCourse c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    jumpToHang(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    Locomotion::Input up;
    up.goUp = true;
    c.run(loco, up, 0.1f);
    EXPECT_EQ(loco.state(), Locomotion::State::Climb);
    c.run(loco, Locomotion::Input{}, 1.5f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 3.0f, 0.05f);
    EXPECT_LT(c.feet().z, -1.5f);
}

TEST(Locomotion, CrouchLetsGoAndDoesNotRegrab) {
    HangCourse c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    jumpToHang(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    Locomotion::Input drop = forward(); // still steering into the wall
    drop.crouch = true;
    c.run(loco, drop, 0.05f);
    EXPECT_EQ(loco.state(), Locomotion::State::Air);
    c.run(loco, forward(), 1.5f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 0.0f, 0.05f);
}
// Hurt while climbing (Chaos Buddies' barbed wire): the hands let go, from a
// hang and in the middle of the climb up, and the body falls back down.
TEST(Locomotion, LoseGripDropsFromAHangAndFromAClimb) {
    HangCourse c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    EXPECT_FALSE(loco.loseGrip()); // on the ground: nothing to let go of
    jumpToHang(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    EXPECT_TRUE(loco.loseGrip());
    EXPECT_EQ(loco.state(), Locomotion::State::Air);
    c.run(loco, forward(), 1.5f); // still pushing at the wall: no regrab
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 0.0f, 0.05f);

    jumpToHang(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    Locomotion::Input up;
    up.goUp = true;
    c.run(loco, up, 0.1f);
    ASSERT_EQ(loco.state(), Locomotion::State::Climb);
    EXPECT_TRUE(loco.loseGrip());
    c.run(loco, Locomotion::Input{}, 1.5f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_LT(c.feet().y, 0.1f); // back at the foot of the wall, not on top
}

// A wall a little over wallClimbMaxHeight can't be run up (Chaos Buddies'
// base walls are 4.5 m for this): the run-up and jump end on the ground.
TEST(Locomotion, WallJustOverTheClimbHeightCannotBeClimbed) {
    Course c;
    c.box({ 0, 2.25f, -6.0f }, { 3.0f, 2.25f, 0.15f }); // face near z = -5.85, top at 4.5
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    ASSERT_LT(loco.settings().wallClimbMaxHeight, 4.5f);
    c.run(loco, forward(), 1.4f);
    Locomotion::Input up = forward();
    up.goUp = true;
    bool held = false;
    for (int i = 0; i < 150; ++i) {
        loco.update(up, kDt);
        c.world.step(kDt);
        up.goUp = (i % 20) == 0; // keeps trying
        held = held || loco.state() == Locomotion::State::Hang || loco.state() == Locomotion::State::Climb;
    }
    EXPECT_FALSE(held);
    c.run(loco, Locomotion::Input{}, 1.0f); // the last jump lands
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_LT(c.feet().y, 0.1f); // at the foot of the wall, not on it
}

// A 0.6 m thick, 3 m wall (the showcase lane's): too thin to stand on,
// so there's no climb, but its top is an edge to hang from, at 15 fps.
TEST(Locomotion, HangsFromAThinWallItCannotStandOn) {
    Course c;
    c.box({ 16.0f, 1.5f, 12.0f }, { 0.3f, 1.5f, 4.0f });
    c.spawn({ 17.2f, 0.01f, 12.0f });
    Locomotion loco(c.world, c.player);
    Locomotion::Input in;
    in.move = glm::vec3(-1, 0, 0);
    const float dt = 1.0f / 15.0f;
    for (int i = 0; i < 30; ++i) {
        in.goUp = (i == 4);
        loco.update(in, dt);
        c.world.step(dt);
    }
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    EXPECT_NEAR(c.feet().y, 3.0f - loco.settings().hangReach, 0.05f);
    EXPECT_NEAR(c.feet().x, 16.3f + loco.settings().radius + 0.05f, 0.05f);
}

// Ledge leaps: hanging near the end of one wall, "go up" toward a second,
// taller wall across a 1 m gap leaps over and hangs from its top.
TEST(Locomotion, LeapsSidewaysAcrossAGapToAHigherEdge) {
    Course c;
    c.box({ 0.0f, 1.5f, -2.0f }, { 1.0f, 1.5f, 0.5f });  // x -1..1, top 3.0
    c.box({ 2.8f, 1.7f, -2.0f }, { 0.8f, 1.7f, 0.5f });  // x 2..3.6, top 3.4
    c.spawn({ 0.6f, 0.01f, 0.0f });
    Locomotion loco(c.world, c.player);
    Locomotion::Input jump = forward();
    jump.goUp = true;
    c.run(loco, jump, 1.2f);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    Locomotion::Input leap = sideways(1.0f);
    leap.goUp = true;
    c.run(loco, leap, 0.05f);
    ASSERT_EQ(loco.state(), Locomotion::State::Leap);
    c.run(loco, Locomotion::Input{}, 0.8f);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    EXPECT_NEAR(loco.hangEdge().y, 3.4f, 0.02f);
    EXPECT_GT(c.feet().x, 2.0f + loco.settings().radius);
    EXPECT_NEAR(c.feet().y, 3.4f - loco.settings().hangReach, 0.05f);
    // Nothing further that way: "go up" sideways climbs instead of leaping.
    c.run(loco, leap, 0.05f);
    EXPECT_NE(loco.state(), Locomotion::State::Leap);
}

// A thin wall (nothing to stand on) under a beam: "go up" leaps up to the
// beam's top.
TEST(Locomotion, LeapsUpToAnEdgeAbove) {
    Course c;
    c.box({ 0.0f, 1.2f, -1.65f }, { 2.0f, 1.2f, 0.15f });   // face z = -1.5, top 2.4
    c.box({ 0.0f, 3.35f, -1.65f }, { 2.0f, 0.25f, 0.15f }); // beam 3.1..3.6
    c.spawn({ 0.0f, 0.01f, 0.0f });
    Locomotion loco(c.world, c.player);
    Locomotion::Input jump = forward();
    jump.goUp = true;
    c.run(loco, jump, 1.2f);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    EXPECT_NEAR(loco.hangEdge().y, 2.4f, 0.02f);
    Locomotion::Input up = forward();
    up.goUp = true;
    c.run(loco, up, 0.05f);
    ASSERT_EQ(loco.state(), Locomotion::State::Leap);
    c.run(loco, Locomotion::Input{}, 0.8f);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    EXPECT_NEAR(loco.hangEdge().y, 3.6f, 0.02f);
    EXPECT_NEAR(c.feet().y, 3.6f - loco.settings().hangReach, 0.05f);
}

namespace {
// A 20 m wall along -Z with its face at x = 0.8, and the runner beside it.
struct WallRunCourse : Course {
    WallRunCourse() { box({ 1.0f, 2.0f, -10.0f }, { 0.2f, 2.0f, 10.0f }); }
};
void sprintAndJump(WallRunCourse& c, Locomotion& loco) {
    c.run(loco, forward(true), 1.0f);
    Locomotion::Input jump = forward(true);
    jump.goUp = true;
    c.run(loco, jump, 0.3f);
}
} // namespace

TEST(Locomotion, JumpingAlongAWallRunsOnIt) {
    WallRunCourse c;
    c.spawn({ 0.25f, 0.01f, 1.0f });
    Locomotion loco(c.world, c.player);
    sprintAndJump(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::WallRun);
    EXPECT_EQ(loco.wallRunSide(), 1.0f); // heading -Z, the wall at +X is on the right
    const glm::vec3 start = c.feet();
    c.run(loco, forward(true), 0.4f);
    EXPECT_EQ(loco.state(), Locomotion::State::WallRun);
    EXPECT_LT(c.feet().z, start.z - 1.5f);                       // running along it
    EXPECT_NEAR(c.feet().x, 0.8f - loco.settings().radius - 0.05f, 0.05f); // beside it
    EXPECT_GT(c.feet().y, 0.5f);                                  // up off the ground
    // It ends: gravity wins, the runner lands and keeps running.
    c.run(loco, forward(true), 2.0f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 0.0f, 0.05f);
}

TEST(Locomotion, WallJumpKicksOffTheWall) {
    WallRunCourse c;
    c.spawn({ 0.25f, 0.01f, 1.0f });
    Locomotion loco(c.world, c.player);
    sprintAndJump(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::WallRun);
    c.run(loco, forward(true), 0.2f);
    Locomotion::Input kick = forward(true);
    kick.goUp = true;
    c.run(loco, kick, 0.05f);
    EXPECT_EQ(loco.state(), Locomotion::State::Air);
    EXPECT_TRUE(loco.jumped() || c.world.characterVelocity(c.player).y > 2.0f);
    EXPECT_LT(c.world.characterVelocity(c.player).x, -2.0f); // away from the wall
    c.run(loco, forward(true), 2.0f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_LT(c.feet().x, -0.5f);
}

// Walking (too slow) and jumping next to a wall is only a jump.
TEST(Locomotion, SlowJumpNextToAWallIsNoWallRun) {
    WallRunCourse c;
    c.spawn({ 0.25f, 0.01f, 1.0f });
    Locomotion loco(c.world, c.player);
    c.run(loco, forward(), 1.0f);
    Locomotion::Input jump = forward();
    jump.goUp = true;
    for (int i = 0; i < 60; ++i) {
        loco.update(jump, kDt);
        c.world.step(kDt);
        jump.goUp = false;
        ASSERT_NE(loco.state(), Locomotion::State::WallRun);
    }
}

// Wall climb: running at a 4 m wall (too tall to climb straight or to
// reach with a jump) and pressing "go up" runs up it and hangs from the top.
TEST(Locomotion, RunningAtATallWallRunsUpItAndHangs) {
    Course c;
    c.box({ 0, 2.0f, -6.0f }, { 3.0f, 2.0f, 1.0f }); // face at z = -5, top at 4
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    c.run(loco, forward(), 1.25f); // up to running speed, a step from the wall
    ASSERT_GT(loco.groundSpeed(), loco.settings().wallClimbMinSpeed);
    Locomotion::Input up = forward();
    up.goUp = true;
    bool climbed = false;
    for (int i = 0; i < 90 && loco.state() != Locomotion::State::Hang; ++i) {
        loco.update(up, kDt);
        c.world.step(kDt);
        up.goUp = false;
        climbed = climbed || loco.wallClimbing();
    }
    EXPECT_TRUE(climbed);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang) << "feet " << c.feet().y;
    EXPECT_NEAR(loco.hangEdge().y, 4.0f, 0.02f);
    EXPECT_NEAR(c.feet().y, 4.0f - loco.settings().hangReach, 0.05f);
    // And on up from the hang (a 2 m deep top: a climb).
    Locomotion::Input go;
    go.goUp = true;
    c.run(loco, go, 0.1f);
    c.run(loco, Locomotion::Input{}, 1.5f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 4.0f, 0.05f);
}

// Standing still at the same wall, "go up" is only a jump (no run-up).
TEST(Locomotion, StandingAtATallWallIsNoWallClimb) {
    Course c;
    c.box({ 0, 2.0f, -1.5f }, { 3.0f, 2.0f, 1.0f });
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    Locomotion::Input up = forward();
    up.goUp = true;
    loco.update(up, kDt);
    EXPECT_EQ(loco.state(), Locomotion::State::Air);
    EXPECT_FALSE(loco.wallClimbing());
}

// Hang vault: hanging from the thin 3 m wall, "go up" goes over it and
// down to the floor on the far side.
TEST(Locomotion, VaultsOverAThinWallFromAHang) {
    Course c;
    c.box({ 16.0f, 1.5f, 12.0f }, { 0.3f, 1.5f, 4.0f });
    c.spawn({ 17.2f, 0.01f, 12.0f });
    Locomotion loco(c.world, c.player);
    Locomotion::Input in;
    in.move = glm::vec3(-1, 0, 0);
    for (int i = 0; i < 90 && loco.state() != Locomotion::State::Hang; ++i) {
        in.goUp = (i == 4);
        loco.update(in, kDt);
        c.world.step(kDt);
    }
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    Locomotion::Input up;
    up.goUp = true;
    bool vaulted = false;
    float lowestOverTop = 1e9f;
    for (int i = 0; i < 120; ++i) {
        loco.update(up, kDt);
        c.world.step(kDt);
        up.goUp = false;
        vaulted = vaulted || loco.hangVaulting();
        // Over the wall (x 15.7 .. 16.3) the feet stay above its top.
        if (loco.hangVaulting() && std::abs(c.feet().x - 16.0f) < 0.3f) lowestOverTop = std::min(lowestOverTop, c.feet().y);
    }
    EXPECT_TRUE(vaulted);
    EXPECT_GT(lowestOverTop, 2.9f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 0.0f, 0.05f);
    EXPECT_LT(c.feet().x, 15.7f - loco.settings().radius); // on the far side
}

// ---------------------------------------------------------------------------
// ALS mantling (TraversalStyle::Als, khy/Mantle.h)
// ---------------------------------------------------------------------------

namespace {

Locomotion::Settings alsSettings() {
    Locomotion::Settings s;
    s.traversal = Locomotion::TraversalStyle::Als;
    return s;
}

} // namespace

TEST(LocomotionAls, AutoVaultTakesAKneeHighWall) {
    Course c;
    c.box({ 0, 0.3f, -2.0f }, { 2.0f, 0.3f, 0.12f });
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player, alsSettings());
    loco.settings().autoVaultHeight = 1.0f;
    c.run(loco, forward(), 3.0f);
    EXPECT_LT(c.feet().z, -2.5f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
}

TEST(LocomotionAls, LowMantleOntoAChestHighBlock) {
    Course c;
    c.box({ 0, 0.5f, -2.5f }, { 2.0f, 0.5f, 1.5f }); // 1 m block, face at z = -1
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player, alsSettings());
    Locomotion::Input go = forward();
    go.move *= 0.3f;
    c.run(loco, go, 1.2f);
    go.goUp = true;
    c.run(loco, go, 0.05f);
    ASSERT_EQ(loco.state(), Locomotion::State::Climb);
    ASSERT_TRUE(loco.mantling());
    EXPECT_EQ(loco.mantle().type(), khy::MantleType::Low);
    EXPECT_EQ(loco.mantle().asset().clip, "ClimbUp_1m");
    float lastClip = -1.0f, lowest = 1e9f;
    const float startY = c.feet().y;
    for (int i = 0; i < 120 && loco.state() == Locomotion::State::Climb; ++i) {
        EXPECT_GE(loco.mantle().clipTime(), lastClip); // the clip only moves forward
        lastClip = loco.mantle().clipTime();
        lowest = std::min(lowest, c.feet().y);
        c.run(loco, Locomotion::Input{}, kDt);
    }
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_FALSE(loco.mantling());
    EXPECT_NEAR(c.feet().y, 1.0f, 0.06f);
    EXPECT_LT(c.feet().z, -1.2f);
    EXPECT_GT(lowest, startY - 0.15f);
    c.run(loco, Locomotion::Input{}, 0.5f); // and stays up there
    EXPECT_NEAR(c.feet().y, 1.0f, 0.06f);
}

TEST(LocomotionAls, HighMantleOntoATallLedge) {
    Course c;
    c.box({ 0, 0.9f, -2.5f }, { 2.0f, 0.9f, 1.5f }); // 1.8 m: the high mantle
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player, alsSettings());
    Locomotion::Input go = forward(true);
    c.run(loco, go, 0.15f);
    go.goUp = true;
    c.run(loco, go, 0.05f);
    ASSERT_TRUE(loco.mantling()) << loco.probe(glm::vec3(0, 0, -1), loco.settings().sprintSensor).why;
    EXPECT_EQ(loco.mantle().type(), khy::MantleType::High);
    c.run(loco, Locomotion::Input{}, 2.0f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 1.8f, 0.06f);
}

TEST(LocomotionAls, ClassicStyleIsUnchanged) {
    Course c;
    c.box({ 0, 0.5f, -2.5f }, { 2.0f, 0.5f, 1.5f });
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player); // default: Classic
    Locomotion::Input go = forward();
    go.move *= 0.3f;
    c.run(loco, go, 1.2f);
    go.goUp = true;
    c.run(loco, go, 0.05f);
    ASSERT_EQ(loco.state(), Locomotion::State::Climb);
    EXPECT_FALSE(loco.mantling());
}

TEST(LocomotionAls, MantleOntoAMovingPlatformEndsOnIt) {
    Course c;
    RigidWorld::BodyDesc d;
    d.motion = RigidWorld::Motion::Kinematic;
    d.halfExtents = { 2.0f, 0.5f, 1.5f };
    d.position = { 0, 0.5f, -2.5f };
    const RigidWorld::BodyId plat = c.world.add(d);
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player, alsSettings());
    Locomotion::Input go = forward();
    go.move *= 0.3f;
    c.run(loco, go, 1.2f);
    go.goUp = true;
    c.run(loco, go, 0.05f);
    ASSERT_TRUE(loco.mantling());
    // The platform slides sideways (+X) at 1 m/s while we climb.
    glm::vec3 at = d.position;
    for (int i = 0; i < 150 && loco.state() == Locomotion::State::Climb; ++i) {
        at.x += kDt;
        c.world.moveKinematic(plat, at, glm::quat(1, 0, 0, 0), kDt);
        loco.update(Locomotion::Input{}, kDt);
        c.world.step(kDt);
    }
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 1.0f, 0.08f);
    EXPECT_GT(c.feet().x, 0.4f); // carried along, not left where it started
    EXPECT_LT(std::abs(c.feet().x - c.world.position(plat).x), 0.35f);
}

TEST(LocomotionAls, FallingCatchFromAJump) {
    Course c;
    c.box({ 0, 0.8f, -2.0f }, { 2.0f, 0.8f, 1.0f }); // 1.6 m top, face at z = -1
    c.spawn({ 0, 0.01f, -0.3f });
    Locomotion::Settings s = alsSettings();
    s.hangMinHeight = 3.0f; // no hang: this top is caught and climbed
    Locomotion loco(c.world, c.player, s);
    Locomotion::Input go = forward();
    go.goUp = true;
    c.run(loco, go, 0.02f); // jump (nothing in reach from standing? then a mantle start)
    bool caught = false;
    for (int i = 0; i < 90 && !caught; ++i) {
        Locomotion::Input in = forward();
        loco.update(in, kDt);
        c.world.step(kDt);
        caught = loco.mantling();
    }
    ASSERT_TRUE(caught);
    c.run(loco, Locomotion::Input{}, 2.0f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 1.6f, 0.08f);
}

// ALS climb from a hang: the fromHang mantle, ending on top.
TEST(LocomotionAls, ClimbUpFromAHangTakesTheHangMantle) {
    HangCourse c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player, alsSettings());
    jumpToHang(c, loco);
    ASSERT_EQ(loco.state(), Locomotion::State::Hang);
    Locomotion::Input up;
    up.goUp = true;
    c.run(loco, up, 0.05f);
    ASSERT_EQ(loco.state(), Locomotion::State::Climb);
    ASSERT_TRUE(loco.mantling());
    EXPECT_EQ(loco.mantle().type(), khy::MantleType::FromHang);
    for (int i = 0; i < 240 && loco.state() == Locomotion::State::Climb; ++i) c.run(loco, Locomotion::Input{}, kDt);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 3.0f, 0.06f);
    EXPECT_LT(c.feet().z, -1.5f);
}

// ALS motion warping (khy/MotionWarp.h): the vault follows a clip's own
// rise and fall, bent onto the fence: past it, over it, and on the floor.
namespace {
std::shared_ptr<khy::WarpTrack> inPlaceVault() {
    auto t = std::make_shared<khy::WarpTrack>();
    t->clip = "Vault_Test";
    for (int i = 0; i <= 24; ++i) t->path.emplace_back(0.0f, 0.75f * std::sin(glm::pi<float>() * static_cast<float>(i) / 24.0f), 0.0f);
    t->obstacleHeight = 1.0f;
    EXPECT_TRUE(khy::findVaultWindows(*t));
    return t;
}
} // namespace

TEST(LocomotionAls, WarpedVaultClearsFencesOfAnyDepthAndLands) {
    for (float depth : { 0.15f, 0.5f }) {
        for (float height : { 0.7f, 1.1f }) {
            Course c;
            c.box({ 0, height * 0.5f, -3.0f - depth }, { 3.0f, height * 0.5f, depth }); // face at z = -3
            c.spawn({ 0, 0.01f, 0 });
            Locomotion::Settings s = alsSettings();
            s.vaultWarp = inPlaceVault();
            Locomotion loco(c.world, c.player, s);
            for (int i = 0; i < 120 && loco.probe({ 0, 0, -1 }, loco.settings().walkSensor).kind != Locomotion::Obstacle::Kind::Vault; ++i)
                c.run(loco, forward(), kDt);
            Locomotion::Input go = forward();
            go.goUp = true;
            c.run(loco, go, kDt);
            ASSERT_EQ(loco.state(), Locomotion::State::Vault) << "depth " << depth << " height " << height;
            ASSERT_TRUE(loco.vaultWarping());
            EXPECT_NEAR(loco.vaultWarp().heightScale(), height / 1.0f, 0.06f);
            const float far = -3.0f - 2.0f * depth;
            float lastZ = c.feet().z, lastClip = -1.0f, overTop = 1e9f;
            for (int i = 0; i < 120 && loco.state() == Locomotion::State::Vault; ++i) {
                EXPECT_GE(loco.vaultClipTime(), lastClip);
                lastClip = loco.vaultClipTime();
                c.run(loco, forward(), kDt);
                EXPECT_LE(c.feet().z, lastZ + 1e-4f); // never back
                lastZ = c.feet().z;
                if (c.feet().z < -3.0f && c.feet().z > far) overTop = std::min(overTop, c.feet().y); // the feet above the fence
            }
            EXPECT_EQ(loco.state(), Locomotion::State::Ground);
            EXPECT_LT(c.feet().z, far);
            EXPECT_NEAR(c.feet().y, 0.0f, 0.06f);
            EXPECT_GT(overTop, height * 0.35f) << "depth " << depth << " height " << height; // tucked over it, not through the middle
        }
    }
}

TEST(LocomotionAls, WarpModeMantleEndsOnTheTop) {
    Course c;
    c.box({ 0, 0.5f, -2.5f }, { 2.0f, 0.5f, 1.5f }); // 1 m block, face at z = -1
    c.spawn({ 0, 0.01f, 0 });
    auto set = std::make_shared<khy::MantleSet>(khy::MantleSet::defaults());
    khy::MantleAsset& low = set->low;
    low.follow = khy::MantleFollow::Warp;
    low.warp.path.clear();
    for (int i = 0; i <= 20; ++i) low.warp.path.emplace_back(0.0f, std::min(1.0f, 1.5f * static_cast<float>(i) / 20.0f), 0.0f);
    low.warp.windows = { { "frontLedge", 0.0f, 0.3f }, { "top", 0.3f, low.warp.duration() } };
    low.curve.keys.back().time = low.warp.duration(); // the clip is the warp's length
    Locomotion::Settings s = alsSettings();
    s.mantles = set;
    Locomotion loco(c.world, c.player, s);
    Locomotion::Input go = forward();
    go.move *= 0.3f;
    c.run(loco, go, 1.2f);
    go.goUp = true;
    c.run(loco, go, 0.05f);
    ASSERT_EQ(loco.state(), Locomotion::State::Climb);
    ASSERT_TRUE(loco.mantle().warping());
    for (int i = 0; i < 120 && loco.state() == Locomotion::State::Climb; ++i) c.run(loco, Locomotion::Input{}, kDt);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 1.0f, 0.06f);
    EXPECT_LT(c.feet().z, -1.2f);
}

// ---------------------------------------------------------------------------
// Slide (crouch while sprinting; CB 1.33)
// ---------------------------------------------------------------------------

namespace {
// Sprints `seconds` forward, then presses crouch (held from then on).
Locomotion::Input sprintThenCrouch(Course& c, Locomotion& loco, float seconds) {
    c.run(loco, forward(true), seconds);
    Locomotion::Input in = forward(false);
    in.crouch = true;
    return in;
}
} // namespace

TEST(LocomotionSlide, CrouchAtSprintSpeedSlidesLowAndSlowsDown) {
    Course c;
    c.spawn({ 0, 0.01f, 20.0f });
    Locomotion loco(c.world, c.player);
    Locomotion::Input in = sprintThenCrouch(c, loco, 1.5f);
    ASSERT_GT(loco.groundSpeed(), 5.0f);
    const float z0 = c.feet().z;
    loco.update(in, kDt);
    c.world.step(kDt);
    EXPECT_TRUE(loco.sliding());
    EXPECT_TRUE(loco.slideStarted());
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.world.characterHeight(c.player), loco.settings().slideHeight, 0.01f);
    const float startSpeed = loco.commandedSpeed();
    EXPECT_GT(startSpeed, loco.settings().sprintSpeed); // the push at the start
    c.run(loco, in, 0.5f);
    EXPECT_TRUE(loco.sliding());
    EXPECT_FALSE(loco.slideStarted());
    EXPECT_LT(loco.commandedSpeed(), startSpeed - 1.5f); // friction
    EXPECT_GT(loco.slideProgress(), 0.3f);
    int frames = 0;
    while (loco.sliding() && frames++ < 200) {
        loco.update(in, kDt);
        c.world.step(kDt);
    }
    EXPECT_FALSE(loco.sliding());
    EXPECT_LT(z0 - c.feet().z, 9.0f);
    EXPECT_GT(z0 - c.feet().z, 3.5f); // slid a good way
    // Crouch still held: a crouch walk after it, the capsule back to its height (room here).
    c.run(loco, in, 0.6f);
    EXPECT_NEAR(loco.commandedSpeed(), loco.settings().crouchSpeed, 0.2f);
    EXPECT_NEAR(c.world.characterHeight(c.player), 1.8f, 0.05f);
}

TEST(LocomotionSlide, CrouchAtRunSpeedJustCrouches) {
    Course c;
    c.spawn({ 0, 0.01f, 20.0f });
    Locomotion loco(c.world, c.player);
    c.run(loco, forward(false), 1.5f);
    Locomotion::Input in = forward(false);
    in.crouch = true;
    c.run(loco, in, 0.3f);
    EXPECT_FALSE(loco.sliding());
}

TEST(LocomotionSlide, OffWhenSlideMinSpeedIsZero) {
    Course c;
    c.spawn({ 0, 0.01f, 20.0f });
    Locomotion loco(c.world, c.player);
    loco.settings().slideMinSpeed = 0.0f;
    Locomotion::Input in = sprintThenCrouch(c, loco, 1.5f);
    c.run(loco, in, 0.1f);
    EXPECT_FALSE(loco.sliding());
}

TEST(LocomotionSlide, LettingGoOfCrouchEndsIt) {
    Course c;
    c.spawn({ 0, 0.01f, 20.0f });
    Locomotion loco(c.world, c.player);
    Locomotion::Input in = sprintThenCrouch(c, loco, 1.5f);
    c.run(loco, in, 0.3f);
    ASSERT_TRUE(loco.sliding());
    c.run(loco, forward(false), kDt);
    EXPECT_FALSE(loco.sliding());
    EXPECT_NEAR(c.world.characterHeight(c.player), 1.8f, 0.05f);
}

TEST(LocomotionSlide, SlidesUnderALowBarAndStandsUpPastIt) {
    Course c;
    // A bar 1.1 m over the floor, 1 m deep, 3 m ahead of where the slide starts: too low to run under.
    c.spawn({ 0, 0.01f, 20.0f });
    Locomotion loco(c.world, c.player);
    Locomotion::Input in = sprintThenCrouch(c, loco, 1.5f);
    const float z0 = c.feet().z;
    c.box({ 0, 1.1f + 0.25f, z0 - 3.5f }, { 3.0f, 0.25f, 0.5f });
    float minZ = z0;
    for (int i = 0; i < 120; ++i) {
        loco.update(in, kDt);
        c.world.step(kDt);
        minZ = std::min(minZ, c.feet().z);
        if (!loco.sliding()) break;
    }
    EXPECT_LT(minZ, z0 - 4.2f); // under and past it
    c.run(loco, in, 0.5f);
    EXPECT_NEAR(c.world.characterHeight(c.player), 1.8f, 0.05f);
}

TEST(LocomotionSlide, AWallEndsIt) {
    Course c;
    c.spawn({ 0, 0.01f, 20.0f });
    Locomotion loco(c.world, c.player);
    Locomotion::Input in = sprintThenCrouch(c, loco, 1.5f);
    c.box({ 0, 1.5f, c.feet().z - 1.5f }, { 3.0f, 1.5f, 0.2f });
    c.run(loco, in, 0.8f);
    EXPECT_FALSE(loco.sliding());
}

TEST(LocomotionSlide, SlideJumpKeepsTheSpeed) {
    Course c;
    c.spawn({ 0, 0.01f, 20.0f });
    Locomotion loco(c.world, c.player);
    Locomotion::Input in = sprintThenCrouch(c, loco, 1.5f);
    c.run(loco, in, 0.25f);
    ASSERT_TRUE(loco.sliding());
    Locomotion::Input go = in;
    go.goUp = true;
    loco.update(go, kDt);
    EXPECT_TRUE(loco.jumped());
    EXPECT_TRUE(loco.slideJumped());
    EXPECT_FALSE(loco.sliding());
    EXPECT_EQ(loco.state(), Locomotion::State::Air);
    c.world.step(kDt);
    const float z0 = c.feet().z;
    c.run(loco, in, 0.3f);
    EXPECT_GT((z0 - c.feet().z) / 0.3f, loco.settings().runSpeed); // faster than a run
    EXPECT_NEAR(c.world.characterHeight(c.player), 1.8f, 0.05f);
}

// Task 241 (Kees 2026-11-26): every jump winds up on the ground first. A tap is a skip jump, a hold while standing a
// squat that goes higher the longer it loads, a hold while running a brace step and a long, flat jump.
namespace {
struct JumpRun {
    float windup = 0.0f;       // s on the ground between the press and the take-off
    float peak = 0.0f;         // m the feet rose
    float distance = 0.0f;     // m along the ground from the press to the landing
    float air = 0.0f;          // s from the take-off to the landing
    Locomotion::JumpKind kind = Locomotion::JumpKind::None;
    bool landed = false;
};
// Presses "go up" (held for `holdFor` s, `move` all along) and follows it to the landing.
JumpRun jumpWith(Course& c, Locomotion& loco, Locomotion::Input move, float holdFor) {
    JumpRun r;
    const glm::vec3 start = c.feet();
    Locomotion::Input in = move;
    in.goUp = true;
    in.upHeld = holdFor > 0.0f;
    float t = 0.0f;
    bool off = false;
    for (int i = 0; i < 600; ++i) {
        loco.update(in, kDt);
        c.world.step(kDt);
        t += kDt;
        in.goUp = false;
        in.upHeld = t < holdFor;
        if (!off && loco.jumped()) {
            off = true;
            r.windup = t - kDt;
            r.kind = loco.lastJump();
        }
        if (off) r.peak = std::max(r.peak, c.feet().y - start.y);
        if (off && loco.landed()) {
            r.landed = true;
            r.air = t - kDt - r.windup;
            break;
        }
    }
    r.distance = glm::length(glm::vec2(c.feet().x - start.x, c.feet().z - start.z));
    return r;
}
} // namespace

TEST(LocomotionJump, ATapWindsUpBrieflyThenSkips) {
    Course c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    loco.settings().windup = true;
    const JumpRun r = jumpWith(c, loco, Locomotion::Input{}, 0.0f);
    EXPECT_EQ(r.kind, Locomotion::JumpKind::Skip);
    EXPECT_NEAR(r.windup, loco.settings().skipWindup, 2.0f * kDt) << "on the ground for the push, not off the frame it was pressed";
    EXPECT_GT(r.peak, 1.0f) << "the skip is today's full jump";
    EXPECT_TRUE(r.landed);
}

TEST(LocomotionJump, TapOnReleaseTakesOffTheMomentItIsLetGo) {
    Course c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    loco.settings().windup = true;
    loco.settings().tapOnRelease = true;
    const JumpRun r = jumpWith(c, loco, Locomotion::Input{}, 0.0f);
    EXPECT_EQ(r.kind, Locomotion::JumpKind::Skip);
    EXPECT_LT(r.windup, 1.5f * kDt) << "no skipWindup wait after the let-go (Kees 10 Dec: tap vs hold as other games)";
    EXPECT_TRUE(r.landed);
}

TEST(LocomotionJump, OffItTakesOffTheFrameItIsPressedAsBefore) {
    Course c;
    c.spawn({ 0, 0.01f, 0 });
    Locomotion loco(c.world, c.player);
    const JumpRun r = jumpWith(c, loco, Locomotion::Input{}, 0.0f);
    EXPECT_LT(r.windup, 0.5f * kDt);
    EXPECT_GT(r.peak, 1.0f);
}

TEST(LocomotionJump, AStandingHoldSquatsAndGoesHigherTheLongerItLoads) {
    auto standing = [](float hold) {
        Course c;
        c.spawn({ 0, 0.01f, 0 });
        Locomotion loco(c.world, c.player);
        loco.settings().windup = true;
        return jumpWith(c, loco, Locomotion::Input{}, hold);
    };
    const JumpRun tap = standing(0.0f), half = standing(0.35f), full = standing(0.8f);
    EXPECT_EQ(half.kind, Locomotion::JumpKind::Standing);
    EXPECT_EQ(full.kind, Locomotion::JumpKind::Standing);
    EXPECT_NEAR(full.windup, 0.8f, 2.0f * kDt) << "it springs when let go";
    EXPECT_GT(half.peak, tap.peak * 1.15f);
    EXPECT_GT(full.peak, half.peak);
    EXPECT_LT(full.peak, tap.peak * 1.8f) << "about 1.7x a tap's height at most (squatBoost 0.3)";
    // Held on and on, it goes by itself.
    const JumpRun forever = standing(10.0f);
    EXPECT_NEAR(forever.windup, Locomotion::Settings{}.holdAfter + Locomotion::Settings{}.squatHold, 2.0f * kDt) << "the squat is held squatHold once it is one";
}

TEST(LocomotionJump, ARunningHoldBracesAndJumpsLongAndLow) {
    auto running = [](float hold) {
        Course c;
        c.spawn({ 0, 0.01f, 30 });
        Locomotion loco(c.world, c.player);
        loco.settings().windup = true;
        c.run(loco, forward(true), 1.5f); // up to sprint speed
        return jumpWith(c, loco, forward(true), hold);
    };
    const JumpRun skip = running(0.0f), longJump = running(0.5f);
    EXPECT_EQ(skip.kind, Locomotion::JumpKind::Skip);
    EXPECT_EQ(longJump.kind, Locomotion::JumpKind::Long);
    EXPECT_NEAR(longJump.windup, Locomotion::Settings{}.holdAfter + Locomotion::Settings{}.braceTime, 2.0f * kDt)
        << "the brace step, then off (it does not wait to be let go)";
    EXPECT_LT(longJump.peak, skip.peak) << "flatter";
    EXPECT_GT(longJump.distance, skip.distance * 1.1f) << "and further";
}

// CB G631 r2 (PC 0640e51d8): with only a sprint leaping, a hold at a run was the standing squat (1.60 m on, 1.59 m up).
// At squatMaxSpeed or faster it takes off as the moving jump: the speed kept, lower and further than that squat.
TEST(LocomotionJump, ARunningHoldUnderTheLeapKeepsTheSpeedWithASquatSpeed) {
    auto runHold = [](float squatMax) {
        Course c;
        c.spawn({ 0, 0.01f, 30 });
        Locomotion loco(c.world, c.player);
        loco.settings().windup = true;
        loco.settings().longJumpMinSpeed = loco.settings().runSpeed + 0.5f; // only a sprint leaps
        loco.settings().squatMaxSpeed = squatMax;
        c.run(loco, forward(false), 1.5f); // up to run speed
        return jumpWith(c, loco, forward(false), 0.5f);
    };
    const JumpRun squat = runHold(0.0f), moving = runHold(Locomotion::Settings{}.runSpeed * 0.5f);
    EXPECT_EQ(squat.kind, Locomotion::JumpKind::Standing) << "0: as before";
    EXPECT_EQ(moving.kind, Locomotion::JumpKind::Skip);
    EXPECT_LT(moving.windup, Locomotion::Settings{}.holdAfter + 2.0f * kDt) << "off once it is a hold, no squat";
    EXPECT_LT(moving.peak, squat.peak) << "not the squat's height";
    // (r1 asked distance > 1.5x the squat's: soucouyant 4.32 vs 3.50 m. The squat goes far for its speed: about 25% longer
    // in the air from 1.8x the height, and air steering lifts its 1.3 m/s to airSpeedMin 1.6. So the speed is checked.)
    const float runSpeed = Locomotion::Settings{}.runSpeed;
    EXPECT_GT(moving.distance, squat.distance) << "further";
    EXPECT_GT(moving.distance / (moving.windup + moving.air), runSpeed * 0.9f) << "at the run's speed, press to landing";
    EXPECT_LT(squat.distance / (squat.windup + squat.air), runSpeed * 0.75f) << "the squat stopped the feet";
}

TEST(LocomotionJump, WalkingOffAnEdgeWhileWindingUpStillJumps) {
    Course c;
    c.box({ 0, 0.5f, 0 }, { 1.0f, 0.5f, 0.6f }); // a 1 m block, its edge at z = -0.6
    c.spawn({ 0, 1.01f, -0.45f });
    Locomotion loco(c.world, c.player);
    loco.settings().windup = true;
    c.run(loco, forward(true), 0.05f);
    const JumpRun r = jumpWith(c, loco, forward(true), 0.0f);
    EXPECT_NE(r.kind, Locomotion::JumpKind::None) << "the push was on: off the edge it jumps, it does not just drop";
}

namespace {
// A flat roof 3 m up (its front face at z = -2) and a ladder leaned on its edge at the 4:1 lean, its rails 0.9 m over.
struct LadderCourse : Course {
    LadderCourse() { box({ 0.0f, 1.5f, -4.0f }, { 3.0f, 1.5f, 2.0f }); }
    static Locomotion::Ladder ladder() {
        Locomotion::Ladder l;
        l.base = { 0.0f, 0.0f, -1.25f };
        const glm::vec3 edge(0.0f, 3.0f, -2.0f);
        l.top = edge + glm::normalize(edge - l.base) * 0.9f;
        l.out = { 0.0f, 0.0f, 1.0f };
        l.stepOffAt = 0.9f;
        return l;
    }
};
} // namespace

TEST(Locomotion, ClimbsALadderAndStepsOffOntoTheRoof) {
    LadderCourse c;
    c.spawn({ 0.0f, 0.01f, -0.6f });
    Locomotion loco(c.world, c.player);
    ASSERT_TRUE(loco.mountLadder(LadderCourse::ladder()));
    EXPECT_TRUE(loco.onLadder());
    c.run(loco, forward(), 1.0f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ladder);
    EXPECT_GT(loco.ladderHeight(), 0.2f);                    // going up
    EXPECT_NEAR(loco.ladderSpeed(), loco.settings().ladderClimbSpeed, 0.05f);
    for (int i = 0; i < 600 && loco.onLadder(); ++i) c.run(loco, forward(), kDt); // to the top, and over onto the roof
    c.run(loco, Locomotion::Input{}, 0.5f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_NEAR(c.feet().y, 3.0f, 0.06f);
    EXPECT_LT(c.feet().z, -2.1f);
}

TEST(Locomotion, ClimbsDownALadderAndJumpsOffIt) {
    LadderCourse c;
    c.spawn({ 0.0f, 0.01f, -0.6f });
    Locomotion loco(c.world, c.player);
    ASSERT_TRUE(loco.mountLadder(LadderCourse::ladder()));
    c.run(loco, forward(), 2.0f);
    const float up = loco.ladderHeight();
    EXPECT_GT(up, 0.6f);
    Locomotion::Input back;
    back.move = glm::vec3(0, 0, 1);
    for (int i = 0; i < 600 && loco.onLadder(); ++i) c.run(loco, back, kDt); // down, and off at the foot
    c.run(loco, Locomotion::Input{}, 0.5f);
    EXPECT_EQ(loco.state(), Locomotion::State::Ground);
    EXPECT_LT(c.feet().y, 0.1f);
    // Up again, then "go up": back off it, into the air, away from the ladder.
    ASSERT_TRUE(loco.mountLadder(LadderCourse::ladder()));
    c.run(loco, forward(), 2.0f);
    Locomotion::Input jump;
    jump.goUp = true;
    c.run(loco, jump, 0.1f);
    EXPECT_EQ(loco.state(), Locomotion::State::Air);
    // Too far from the ladder: no mount.
    c.run(loco, Locomotion::Input{}, 2.0f);
    c.world.teleportCharacter(c.player, { 0.0f, 0.01f, 4.0f });
    EXPECT_FALSE(loco.mountLadder(LadderCourse::ladder()));
}

// A body another machine moves (Locomotion::show): what it does comes from the network, for the animation.
TEST(Locomotion, ShowTakesTheNetworksState) {
    Course c;
    c.spawn({ 0, 0, 0 });
    Locomotion loco(c.world, c.player);
    Locomotion::Shown s;
    s.state = Locomotion::State::Hang;
    s.stateTime = 0.4f;
    s.groundSpeed = 2.5f;
    s.fallHeight = 1.2f;
    s.facing = glm::vec3(1, 0, 0);
    s.jumped = true;
    loco.show(s);
    EXPECT_EQ(loco.state(), Locomotion::State::Hang);
    EXPECT_FLOAT_EQ(loco.stateTime(), 0.4f);
    EXPECT_FLOAT_EQ(loco.groundSpeed(), 2.5f);
    // Row 82 round 3: the animation caps the speed at the controller's, so a shown body's controller asks for the speed shown
    // (it asked for nothing, and a remote runner walked).
    EXPECT_FLOAT_EQ(loco.commandedSpeed(), 2.5f);
    EXPECT_FLOAT_EQ(loco.fallHeight(), 1.2f);
    EXPECT_TRUE(loco.jumped());
    EXPECT_FALSE(loco.landed());
    EXPECT_NEAR(loco.facing().x, 1.0f, 1e-5f);
    s.facing = glm::vec3(0.0f); // no facing sent: the last one stays
    loco.show(s);
    EXPECT_NEAR(loco.facing().x, 1.0f, 1e-5f);
}

// G540: stopRise takes the upward speed away and keeps the run (CB's rubble guard used a teleport in place, which
// stopped the run dead on every step up onto a big piece).
TEST(Locomotion, StopRiseKeepsTheRunAndTakesOnlyTheUpwardSpeed) {
    Course c;
    c.spawn({ 0, 0.01f, 20.0f });
    Locomotion loco(c.world, c.player);
    c.run(loco, forward(false), 1.5f);
    const float speed = loco.commandedSpeed();
    ASSERT_GT(speed, 2.0f);
    glm::vec3 v = c.world.characterVelocity(c.player);
    c.world.setCharacterVelocity(c.player, glm::vec3(v.x, 3.0f, v.z));
    loco.stopRise();
    v = c.world.characterVelocity(c.player);
    EXPECT_LE(v.y, 0.0f);
    EXPECT_FLOAT_EQ(loco.commandedSpeed(), speed);
    c.world.setCharacterVelocity(c.player, glm::vec3(v.x, -2.0f, v.z));
    loco.stopRise(); // falling: left alone
    EXPECT_FLOAT_EQ(c.world.characterVelocity(c.player).y, -2.0f);
    loco.teleport(c.feet()); // what the guard did before
    EXPECT_FLOAT_EQ(loco.commandedSpeed(), 0.0f);
}

// G876: the walk's tunables by name (Locomotion::settingRefs), for a game's player_tuning.json and Lua player.tune.
TEST(Locomotion, EveryTunableHasOneNameAndTheFileSetsIt) {
    khy::Locomotion::Settings s;
    const std::vector<khy::SettingRef> refs = khy::Locomotion::settingRefs(s, "locomotion.");
    EXPECT_GT(refs.size(), 90u);
    for (size_t i = 0; i < refs.size(); ++i) {
        EXPECT_EQ(int(refs[i].number != nullptr) + int(refs[i].flag != nullptr) + int(refs[i].whole != nullptr), 1) << refs[i].key;
        for (size_t j = i + 1; j < refs.size(); ++j) EXPECT_NE(refs[i].key, refs[j].key);
    }
    std::string skipped = "unset";
    ASSERT_TRUE(khy::settingRefsFromJson(R"({ "locomotion.runSpeed": 5, "locomotion.windup": true, "locomotion.wallClimbMaxHeight": 0 })", refs, &skipped));
    EXPECT_EQ(skipped, "");
    EXPECT_FLOAT_EQ(s.runSpeed, 5.0f);
    EXPECT_TRUE(s.windup);
    EXPECT_FLOAT_EQ(s.wallClimbMaxHeight, 0.0f);
}
