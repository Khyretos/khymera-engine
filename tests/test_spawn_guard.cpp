// The spawn guard (khy/SpawnGuard.h, Kees 13 Dec: a loader fell through unbuilt yard ground, a truck stood in the
// meteor house): a spawn needs ground under it within 2 m, room (no building, wall or piece where it stands) and,
// when the map's bounds are given, a place on the map.

#include "khy/SpawnGuard.h"

#include <gtest/gtest.h>

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <string>

namespace {

using khy::RigidWorld;

RigidWorld::Settings single() {
    RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

RigidWorld::BodyId box(RigidWorld& w, glm::vec3 centre, glm::vec3 half, RigidWorld::Motion m = RigidWorld::Motion::Static) {
    RigidWorld::BodyDesc d;
    d.shape = RigidWorld::Shape::Box;
    d.motion = m;
    d.halfExtents = half;
    d.position = centre;
    return w.add(d);
}

// A truck-sized box standing with its bottom at `bottom`.
khy::SpawnShape truck(glm::vec3 bottom, float yawDegrees = 0.0f) {
    khy::SpawnShape s;
    s.what = "vehicle";
    s.name = "truck";
    s.half = glm::vec3(1.1f, 1.0f, 2.6f);
    s.rotation = glm::angleAxis(glm::radians(yawDegrees), glm::vec3(0.0f, 1.0f, 0.0f));
    s.centre = bottom + glm::vec3(0.0f, s.half.y, 0.0f);
    return s;
}

} // namespace

TEST(SpawnGuard, ATruckOnBuiltGroundInTheOpenPasses) {
    RigidWorld w(single());
    box(w, { 0, -0.5f, 0 }, { 30, 0.5f, 30 }); // the yard's ground
    box(w, { 10, 2, 0 }, { 3, 2, 3 });         // a house beside it
    const khy::SpawnGuardSettings g;
    EXPECT_TRUE(khy::checkSpawn(w, truck({ 0, 0.3f, 0 }), g).ok) << "0.3 m over the ground: it drops onto it";
    EXPECT_TRUE(khy::checkSpawn(w, truck({ 5.85f, 0.0f, 0 }), g).ok) << "a few cm from the house's wall: a touch is no clash";
    EXPECT_TRUE(khy::checkSpawn(w, truck({ 0, -0.03f, 0 }), g).ok) << "sunk a few cm into the ground";
}

TEST(SpawnGuard, NoGroundUnderItFails) {
    RigidWorld w(single());
    box(w, { -20, -0.5f, 0 }, { 10, 0.5f, 10 }); // the built part of the yard, x -30..-10
    const khy::SpawnGuardSettings g;
    const khy::SpawnCheck c = khy::checkSpawn(w, truck({ 5, 0.4f, 0 }), g);
    EXPECT_FALSE(c.ok) << "over yard ground that is not built yet: it would fall";
    EXPECT_NE(c.why.find("no ground"), std::string::npos) << c.why;
    EXPECT_FALSE(khy::checkSpawn(w, truck({ -20, 2.5f, 0 }), g).ok) << "2.5 m up: more than the 2 m it may drop";
    EXPECT_TRUE(khy::checkSpawn(w, truck({ -20, 1.9f, 0 }), g).ok);
}

TEST(SpawnGuard, InsideAHouseFails) {
    RigidWorld w(single());
    box(w, { 0, -0.5f, 0 }, { 30, 0.5f, 30 });
    const RigidWorld::BodyId wall = box(w, { 0, 1.5f, 0 }, { 0.1f, 1.5f, 4 });                       // a wall it straddles
    box(w, { 8, 0.5f, 8 }, { 0.3f, 0.3f, 0.3f }, RigidWorld::Motion::Dynamic);                          // a breakable piece
    const khy::SpawnGuardSettings g;
    const khy::SpawnCheck c = khy::checkSpawn(w, truck({ 0, 0, 0 }), g);
    EXPECT_FALSE(c.ok);
    EXPECT_EQ(c.clash, wall) << c.why;
    EXPECT_FALSE(khy::checkSpawn(w, truck({ 8, 0, 8 }), g).ok) << "on a loose piece of the house";
    EXPECT_FALSE(khy::checkSpawn(w, truck({ 1.5f, 0, 0 }, 90.0f), g).ok) << "turned across the wall";
    EXPECT_TRUE(khy::checkSpawn(w, truck({ 3, 0, 0 }), g).ok) << "clear of the wall";
    EXPECT_TRUE(khy::checkSpawn(w, truck({ 0, 0, 0 }), g, { wall }).ok) << "its own bodies are not in its way";
}

TEST(SpawnGuard, ATrailersBedIsGroundToo) {
    RigidWorld w(single());
    box(w, { 0, -0.5f, 0 }, { 30, 0.5f, 30 });
    box(w, { 0, 0.6f, 0 }, { 1.2f, 0.1f, 3.0f }, RigidWorld::Motion::Dynamic); // the bed, top at 0.7 m
    khy::SpawnShape loader = truck({ 0, 0.75f, 0 });
    loader.half = glm::vec3(0.7f, 0.9f, 1.4f);
    loader.centre = glm::vec3(0, 0.75f + 0.9f, 0);
    EXPECT_TRUE(khy::checkSpawn(w, loader, {}).ok) << "a mini loader driven onto the trailer";
}

TEST(SpawnGuard, OutsideTheMapFailsWhenItsBoundsAreGiven) {
    RigidWorld w(single());
    box(w, { 0, -0.5f, 0 }, { 300, 0.5f, 300 }); // a ground plane far past the map
    khy::SpawnGuardSettings g;
    EXPECT_TRUE(khy::checkSpawn(w, truck({ 150, 0, 0 }), g).ok) << "without bounds the ground decides";
    g.haveBounds = true;
    g.boundsMin = glm::vec2(-100.0f);
    g.boundsMax = glm::vec2(100.0f);
    EXPECT_FALSE(khy::checkSpawn(w, truck({ 150, 0, 0 }), g).ok);
    EXPECT_TRUE(khy::checkSpawn(w, truck({ 50, 0, -50 }), g).ok);
}

TEST(SpawnGuard, APlayerInAWallFailsAndBesideItPasses) {
    RigidWorld w(single());
    box(w, { 0, -0.5f, 0 }, { 30, 0.5f, 30 });
    box(w, { 0, 1.5f, 0 }, { 0.15f, 1.5f, 5 });
    khy::SpawnShape p;
    p.what = "player";
    p.name = "Player";
    const RigidWorld::CharacterDesc body;
    p.half = glm::vec3(body.radius, 0.5f * body.height, body.radius);
    p.centre = glm::vec3(0.1f, p.half.y, 0);
    EXPECT_FALSE(khy::checkSpawn(w, p, {}).ok);
    p.centre.x = 0.5f;
    EXPECT_TRUE(khy::checkSpawn(w, p, {}).ok);
}

// CB jumpfollow (13 Dec): player 1 started inside the red base facing its wall and ran straight into it: the proof was
// worthless. A player facing a wall closer than clearAhead (2 m) fails; turned away, or 3 m back, it passes.
TEST(SpawnGuard, APlayerFacingAWallCloseByFails) {
    RigidWorld w(single());
    box(w, { 0, -0.5f, 0 }, { 30, 0.5f, 30 });
    box(w, { 0, 1.5f, 0 }, { 0.15f, 1.5f, 5 }); // a wall across x = 0
    khy::SpawnShape p;
    p.what = "player";
    p.name = "Player";
    const RigidWorld::CharacterDesc body;
    p.half = glm::vec3(body.radius, 0.5f * body.height, body.radius);
    p.centre = glm::vec3(1.2f, p.half.y, 0);
    p.facing = glm::vec3(-1, 0, 0); // toward it, 1 m away
    const khy::SpawnCheck bad = khy::checkSpawn(w, p, {});
    EXPECT_FALSE(bad.ok);
    EXPECT_NE(bad.why.find("faces a wall"), std::string::npos) << bad.why;
    p.facing = glm::vec3(1, 0, 0); // turned away
    EXPECT_TRUE(khy::checkSpawn(w, p, {}).ok);
    p.facing = glm::vec3(-1, 0, 0);
    p.centre.x = 3.0f; // 2.7 m of room
    EXPECT_TRUE(khy::checkSpawn(w, p, {}).ok);
    p.facing = glm::vec3(0.0f);
    p.centre.x = 1.2f; // no facing given: no look ahead
    EXPECT_TRUE(khy::checkSpawn(w, p, {}).ok);
}

// dungeon_demo's tour (Windows, 13 Dec): each leg of its route steered toward a wall that the route turns away from 5.7 m short
// of it, and the 8 m run check stopped every tour. A run that ends upTo metres ahead needs only that much free.
TEST(SpawnGuard, ARunNeedsRoomOnlyAsFarAsItGoes) {
    RigidWorld w(single());
    box(w, { 0, -0.5f, 0 }, { 30, 0.5f, 30 });
    box(w, { 0, 1.5f, 0 }, { 0.15f, 1.5f, 5 }); // a wall across x = 0
    khy::SpawnShape p;
    p.what = "scripted run";
    p.name = "Player";
    const RigidWorld::CharacterDesc body;
    p.half = glm::vec3(body.radius, 0.5f * body.height, body.radius);
    p.centre = glm::vec3(6.0f, p.half.y, 0);
    p.facing = glm::vec3(-1, 0, 0); // about 5.6 m of room ahead
    const khy::SpawnGuardSettings base;
    EXPECT_FALSE(khy::checkSpawn(w, p, khy::spawnguard::runSettings(base)).ok) << "a run on and on needs 8 m";
    EXPECT_TRUE(khy::checkSpawn(w, p, khy::spawnguard::runSettings(base, 3.0f)).ok) << "a leg that ends 3 m ahead";
    EXPECT_FALSE(khy::checkSpawn(w, p, khy::spawnguard::runSettings(base, 7.0f)).ok) << "a leg through the wall still fails";
    EXPECT_FLOAT_EQ(khy::spawnguard::runSettings(base, 20.0f).clearAhead, base.runClear);
}

// G172 (walk_demo's stairs proof on 15ad44dee: 734 "faces a wall" lines on the runs up the stone stairs): the look ahead met
// a riser at chest height. A flight is walked up, not into: a run toward stairs passes; a wall at the head of the flight within
// the run's reach still fails.
TEST(SpawnGuard, StairsAheadAreNoWallButAWallAtTheirHeadIs) {
    RigidWorld w(single());
    box(w, { 0, -0.5f, 0 }, { 30, 0.5f, 30 });
    for (int k = 1; k <= 8; ++k) { // 0.2 m risers, 0.3 m treads, front edges from x = 4 back to 1.9, the flight's top on to x = -3
        const float front = 4.0f - 0.3f * float(k - 1);
        box(w, { 0.5f * (front - 3.0f), 0.1f * float(k), 0 }, { 0.5f * (front + 3.0f), 0.1f * float(k), 1.0f });
    }
    khy::SpawnShape p;
    p.what = "scripted run";
    p.name = "Player";
    const RigidWorld::CharacterDesc body;
    p.half = glm::vec3(body.radius, 0.5f * body.height, body.radius);
    p.centre = glm::vec3(6.0f, p.half.y, 0);
    p.facing = glm::vec3(-1, 0, 0); // up the flight
    const khy::SpawnGuardSettings run = khy::spawnguard::runSettings(khy::SpawnGuardSettings{});
    const khy::SpawnCheck up = khy::checkSpawn(w, p, run);
    EXPECT_TRUE(up.ok) << up.why;
    khy::SpawnGuardSettings old = run;
    old.stepUp = 0.0f;
    EXPECT_FALSE(khy::checkSpawn(w, p, old).ok) << "stepUp 0: every face is a wall (before G172)";
    box(w, { -1.0f, 2.6f, 0 }, { 0.15f, 2.5f, 3.0f }); // a wall on the flight's top, 1 m past its last riser
    const khy::SpawnCheck walled = khy::checkSpawn(w, p, run);
    EXPECT_FALSE(walled.ok);
    EXPECT_NE(walled.why.find("faces a wall"), std::string::npos) << walled.why;
}

// The fall guard (KD, 13 Dec: a test flew a loader 141 m into the void and nothing said so). Under y -5 with no static
// ground under it, or under -1000 m, a watched thing has fallen out of the level; a level built lower, with ground under
// it, is fine, and a loose piece under it is not ground.
TEST(SpawnGuard, AFallOutOfTheLevelIsSeenAndALowLevelIsNot) {
    RigidWorld w(single());
    box(w, { 0, -0.5f, 0 }, { 30, 0.5f, 30 });                                  // the street at y 0
    box(w, { 100, -20.5f, 0 }, { 20, 0.5f, 20 });                                // a quarry floor at y -20
    box(w, { -100, -30.0f, 0 }, { 1, 1, 1 }, RigidWorld::Motion::Dynamic);       // a loose crate falling too
    const khy::SpawnGuardSettings g;
    EXPECT_EQ(khy::checkFall(w, { 0, 1, 0 }, g), "") << "on the street";
    EXPECT_EQ(khy::checkFall(w, { 60, -3, 0 }, g), "") << "under the street but above the floor: still in the air, not out";
    EXPECT_EQ(khy::checkFall(w, { 100, -18, 0 }, g), "") << "in the quarry: ground under it";
    const std::string out = khy::checkFall(w, { 60, -10, 0 }, g);
    EXPECT_NE(out.find("no ground under it"), std::string::npos) << out;
    EXPECT_NE(khy::checkFall(w, { -100, -10, 0 }, g), "") << "a loose crate under it is not ground";
    EXPECT_NE(khy::checkFall(w, { 100, -1500, 0 }, g).find("below"), std::string::npos) << "far down, whatever is under it";
    EXPECT_NE(khy::checkFall(w, { 0, std::nanf(""), 0 }, g), "") << "a position that is not a number";
}

// A player is round (its capsule): beside a wall's end (a door jamb's edge 0.33 m from its middle, its capsule 0.30 m) it
// touches nothing and passes, where the square box round it put a corner into the wall (Windows e9955afe5: the house
// tour failed 57 times at doors). In a wall it still fails.
TEST(SpawnGuard, ARoundPlayerBesideAWallsEdgePassesAndInTheWallFails) {
    RigidWorld w(single());
    box(w, { 0, -0.5f, 0 }, { 30, 0.5f, 30 });
    box(w, { -1.0f, 1.5f, -1.0f }, { 1.0f, 1.5f, 1.0f }); // its edge up the corner at x 0, z 0
    khy::SpawnShape p;
    p.what = "player";
    p.name = "Player";
    const RigidWorld::CharacterDesc body;
    p.half = glm::vec3(body.radius, 0.5f * body.height, body.radius);
    p.centre = glm::vec3(0.22f, p.half.y, 0.24f);
    EXPECT_FALSE(khy::checkSpawn(w, p, {}).ok) << "the square box's corner is in the wall";
    p.round = true;
    EXPECT_TRUE(khy::checkSpawn(w, p, {}).ok) << khy::checkSpawn(w, p, {}).why;
    p.centre = glm::vec3(0.1f, p.half.y, -0.5f); // 0.1 m from the wall's face: the capsule is in it
    EXPECT_FALSE(khy::checkSpawn(w, p, {}).ok);
}

// G777 (QW 14 Dec, theory): "the ground ray may skip invisible static bodies". It can't: the physics world has no
// visibility at all (a body is drawn by a model, if any; the ray asks Jolt's query layer, which sees every static and
// moving body), and every body in these tests is a body with no model. Settled here for the kinds a level is made of:
// a model-less static slab, a static triangle mesh (a Synty floor, even seen from under its back face), a kinematic
// platform, and a player sunk a little into the slab. What is NOT ground, on purpose: falling
// rubble (BodyDesc::debris, characters pass through it) and cloth-only proxies, because a player would fall through both.
TEST(SpawnGuard, InvisibleStaticBodiesAreGroundAndRubbleIsNot) {
    const auto player = [](glm::vec3 feet) {
        khy::SpawnShape p;
        p.what = "player";
        p.name = "Player";
        const RigidWorld::CharacterDesc body;
        p.half = glm::vec3(body.radius, 0.5f * body.height, body.radius);
        p.centre = feet + glm::vec3(0.0f, p.half.y, 0.0f);
        return p;
    };
    const khy::SpawnGuardSettings g;
    {
        RigidWorld w(single());
        box(w, { 0, 4.75f, 0 }, { 3, 0.25f, 3 }); // a model-less slab in the air, top at 5 m
        EXPECT_TRUE(khy::checkSpawn(w, player({ 0, 5.0f, 0 }), g).ok) << "on an invisible static slab";
        EXPECT_TRUE(khy::checkSpawn(w, player({ 0, 4.8f, 0 }), g).ok) << "sunk 0.2 m into it (within skipBottom)";
    }
    {
        RigidWorld w(single());
        RigidWorld::BodyDesc d;
        d.shape = RigidWorld::Shape::Mesh;
        d.motion = RigidWorld::Motion::Static;
        d.points = { { -5, 0, -5 }, { 5, 0, -5 }, { 5, 0, 5 }, { -5, 0, 5 } };
        d.indices = { 0, 2, 1, 0, 3, 2 }; // facing up
        d.position = glm::vec3(0, 3, 0);
        w.add(d);
        EXPECT_TRUE(khy::checkSpawn(w, player({ 0, 3.0f, 0 }), g).ok) << "on a static triangle floor";
        d.indices = { 0, 1, 2, 0, 2, 3 }; // the same floor wound the other way (an open or flipped Synty mesh)
        d.position = glm::vec3(20, 3, 0);
        w.add(d);
        EXPECT_TRUE(khy::checkSpawn(w, player({ 20, 3.0f, 0 }), g).ok) << "on its back face";
    }
    {
        RigidWorld w(single());
        box(w, { 0, 0.9f, 0 }, { 2, 0.1f, 2 }, RigidWorld::Motion::Kinematic); // a lift platform, top at 1 m
        EXPECT_TRUE(khy::checkSpawn(w, player({ 0, 1.0f, 0 }), g).ok) << "on a kinematic platform";
    }
    {
        RigidWorld w(single());
        RigidWorld::BodyDesc d;
        d.shape = RigidWorld::Shape::Box;
        d.motion = RigidWorld::Motion::Dynamic;
        d.halfExtents = glm::vec3(2, 0.1f, 2);
        d.position = glm::vec3(0, 0.9f, 0);
        d.debris = true;
        w.add(d);
        const khy::SpawnCheck c = khy::checkSpawn(w, player({ 0, 1.0f, 0 }), g);
        EXPECT_FALSE(c.ok) << "on falling rubble only: the player passes through it";
        EXPECT_NE(c.why.find("no ground"), std::string::npos) << c.why;
    }
}
