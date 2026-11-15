// Task 188: a gun shoots where it points and points where you aim
// (kke/GunAim.h), bullets stay stuck where they stop (kke::StuckRounds),
// hit and push what another physics world holds (Projectiles::otherCast),
// don't pass through a one-sided surface, and a teleport under the ground
// comes up onto it (task 166b).
#include "kke/GunAim.h"
#include "kke/Locomotion.h"
#include "kke/Projectiles.h"
#include "kke/RigidWorld.h"
#include "kke/StuckRounds.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <cmath>
#include <vector>

namespace {

kke::RigidWorld::Settings single() {
    kke::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

// A gun along +X with its muzzle 0.6 m out and 5 cm over the grip.
const glm::vec3 kGrip(0.0f), kMuzzle(0.6f, 0.05f, 0.0f), kForward(1.0f, 0.0f, 0.0f);

} // namespace

TEST(GunAim, PointedAtTheTargetTheBarrelLiesOnTheLineFromItsMuzzle) {
    // Held turned 30 degrees off, in a hand at the shoulder.
    const glm::mat4 held = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.4f, 0.0f)) * glm::rotate(glm::mat4(1.0f), glm::radians(30.0f), glm::vec3(0, 1, 0));
    for (const glm::vec3 target : { glm::vec3(20.0f, 1.0f, -8.0f), glm::vec3(2.0f, 1.6f, -0.5f), glm::vec3(8.0f, 3.0f, -6.0f) }) {
        EXPECT_GT(kke::barrelOffTarget(held, kMuzzle, kForward, target), 5.0f);
        const glm::mat4 aimed = kke::pointGunAt(held, kGrip, kMuzzle, kForward, target, 1.0f);
        EXPECT_LT(kke::barrelOffTarget(aimed, kMuzzle, kForward, target), 0.1f) << target.x << " " << target.y << " " << target.z;
        // The grip stays in the hand.
        EXPECT_LT(glm::length(glm::vec3(aimed[3]) - glm::vec3(held[3])), 1e-4f);
    }
}

TEST(GunAim, HalfTheWeightTurnsHalfWayAndATargetBehindIsNotReachedByTheWrist) {
    const glm::mat4 held(1.0f);
    const glm::vec3 target = glm::vec3(10.0f, 0.05f, 0.0f) + glm::vec3(0.0f, 0.0f, 10.0f * std::tan(glm::radians(20.0f)));
    const float before = kke::barrelOffTarget(held, kMuzzle, kForward, target);
    const float half = kke::barrelOffTarget(kke::pointGunAt(held, kGrip, kMuzzle, kForward, target, 0.5f), kMuzzle, kForward, target);
    EXPECT_NEAR(half, before * 0.5f, 1.5f);
    // Straight behind: at most the limit.
    const glm::mat4 back = kke::pointGunAt(held, kGrip, kMuzzle, kForward, glm::vec3(-10.0f, 0.3f, 0.5f), 1.0f, 35.0f);
    const float turned = glm::degrees(std::acos(glm::clamp(glm::dot(kke::barrelDirection(back, kForward), kForward), -1.0f, 1.0f)));
    EXPECT_LE(turned, 35.5f);
}

TEST(GunAim, AShotWaitsForTheBarrelAndLeavesOnceItIsOnTheLine) {
    kke::ShotGate gate;
    EXPECT_FALSE(gate.update(1.0f / 60.0f, 0.0f)); // nothing asked
    gate.request();
    EXPECT_TRUE(gate.waiting());
    EXPECT_FALSE(gate.update(1.0f / 60.0f, 25.0f)); // the gun still coming up
    EXPECT_FALSE(gate.update(1.0f / 60.0f, 9.0f));
    EXPECT_TRUE(gate.update(1.0f / 60.0f, 1.0f));   // on the line: it leaves
    EXPECT_FALSE(gate.waiting());
    EXPECT_NEAR(gate.lastWait(), 2.0f / 60.0f, 1e-4f);
    // A gun that can't line up (against a wall) still fires, after maxWait.
    gate.request();
    int frames = 0;
    while (!gate.update(1.0f / 60.0f, 40.0f) && frames < 100) ++frames;
    EXPECT_NEAR(static_cast<float>(frames) / 60.0f, gate.settings.maxWait, 2.0f / 60.0f);
}

TEST(StuckRounds, ARoundStuckInACrateRidesAlongWhenTheCrateIsKnockedAway) {
    kke::RigidWorld w(single());
    kke::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.3f);
    d.position = glm::vec3(0.0f, 5.0f, 0.0f);
    d.mass = 10.0f;
    const kke::RigidWorld::BodyId crate = w.add(d);
    kke::RigidWorld::BodyDesc wall;
    wall.motion = kke::RigidWorld::Motion::Static;
    wall.halfExtents = glm::vec3(1.0f, 1.0f, 0.1f);
    wall.position = glm::vec3(0.0f, 1.0f, -10.0f);
    const kke::RigidWorld::BodyId fixed = w.add(wall);
    kke::StuckRounds rounds;
    rounds.add(w, crate, glm::vec3(0.0f, 5.0f, 0.3f), glm::vec3(0.0f, 0.0f, -400.0f));
    rounds.add(w, fixed, glm::vec3(0.2f, 1.0f, -9.9f), glm::vec3(0.0f, 0.0f, -400.0f));
    const glm::vec3 offset = rounds.placed(w, 0).point - w.position(crate);
    w.addVelocity(crate, glm::vec3(3.0f, 0.0f, 0.0f));
    w.setAngularVelocity(crate, glm::vec3(0.0f, 4.0f, 0.0f));
    for (int i = 0; i < 30; ++i) w.step(1.0f / 60.0f);
    // Still at the same spot of the crate (turned with it), the wall's where it was.
    EXPECT_NEAR(glm::length(rounds.placed(w, 0).point - w.position(crate)), glm::length(offset), 1e-3f);
    EXPECT_NEAR(glm::length(glm::vec3(w.rotation(crate) * glm::vec3(0, 0, 0.3f)) - (rounds.placed(w, 0).point - w.position(crate))), 0.0f, 1e-3f);
    EXPECT_NEAR(glm::length(rounds.placed(w, 1).point - glm::vec3(0.2f, 1.0f, -9.9f)), 0.0f, 1e-5f);
    // One small mesh for all: 13 corners, 54 indices a round.
    std::vector<kke::Vertex> v;
    std::vector<uint32_t> idx;
    rounds.build(w, v, idx);
    EXPECT_EQ(v.size(), 26u);
    EXPECT_EQ(idx.size(), 108u);
    // The crate gone: its round goes with it; the oldest goes past max.
    w.remove(crate);
    rounds.update(w);
    EXPECT_EQ(rounds.count(), 1u);
    rounds.settings.max = 3;
    for (int i = 0; i < 5; ++i) rounds.add(w, fixed, glm::vec3(0.0f, 1.0f, -9.9f), glm::vec3(0.0f, 0.0f, -1.0f));
    EXPECT_EQ(rounds.count(), 3u);
}

TEST(Projectiles, ABulletStopsInTheOtherWorldWhenItIsNearerAndHandsItItsMomentum) {
    kke::RigidWorld w(single());
    kke::RigidWorld::BodyDesc wall;
    wall.motion = kke::RigidWorld::Motion::Static;
    wall.halfExtents = glm::vec3(2.0f, 2.0f, 0.2f);
    wall.position = glm::vec3(0.0f, 0.0f, -20.0f);
    w.add(wall);
    kke::Projectiles shots(w);
    // The other world: a pane at z = -10 (a FEMFX glass, say), as a plane.
    int casts = 0;
    shots.otherCast = [&casts](const glm::vec3& from, const glm::vec3& dir, float reach) {
        ++casts;
        kke::IPhysicsWorld::Hit h;
        if (dir.z >= 0.0f) return h;
        const float t = (-10.0f - from.z) / dir.z;
        if (t < 0.0f || t > reach) return h;
        h.hit = true;
        h.distance = t;
        h.point = from + dir * t;
        h.normal = glm::vec3(0.0f, 0.0f, 1.0f);
        h.body = 7;
        return h;
    };
    glm::vec3 pushed(0.0f);
    uint64_t pushedBody = 0;
    shots.otherPush = [&](const kke::IPhysicsWorld::Hit& o, const glm::vec3& j) {
        pushed += j;
        pushedBody = o.body;
    };
    std::vector<kke::Projectiles::Hit> hits;
    shots.onHit = [&hits](const kke::Projectiles::Hit& h) { hits.push_back(h); };
    shots.pushScale = 2.0f;
    shots.fire(glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 0.0f, -380.0f), kke::Projectiles::pistol());
    for (int i = 0; i < 10; ++i) shots.step(1.0f / 60.0f);
    ASSERT_EQ(hits.size(), 1u); // the pane, not the wall behind it
    EXPECT_TRUE(hits[0].other);
    EXPECT_TRUE(hits[0].stopped);
    EXPECT_EQ(hits[0].otherBody, 7u);
    EXPECT_EQ(pushedBody, 7u);
    EXPECT_NEAR(hits[0].point.z, -10.0f, 1e-3f);
    // Its momentum (8 g at ~380 m/s, a little slowed), x pushScale.
    EXPECT_NEAR(-pushed.z, 2.0f * 0.008f * glm::length(hits[0].velocity), 0.01f);
    EXPECT_GT(-pushed.z, 2.0f * 0.008f * 360.0f);
    EXPECT_GT(casts, 0);
    EXPECT_TRUE(shots.shots().empty());
}

TEST(Projectiles, ABulletStopsInAOneSidedSurfaceInsteadOfPassingThrough) {
    // The ground as a single triangle mesh (Synty floors, a terrain): no far
    // side. The ray back from beyond used to meet the face it went in by and
    // call it 0 m thick: every bullet went through the floor.
    kke::RigidWorld w(single());
    kke::RigidWorld::BodyDesc g;
    g.shape = kke::RigidWorld::Shape::Mesh;
    g.motion = kke::RigidWorld::Motion::Static;
    g.points = { { -20, 0, -20 }, { 20, 0, -20 }, { 20, 0, 20 }, { -20, 0, 20 } };
    g.indices = { 0, 2, 1, 0, 3, 2 };
    w.add(g);
    kke::Projectiles shots(w);
    std::vector<kke::Projectiles::Hit> hits;
    shots.onHit = [&hits](const kke::Projectiles::Hit& h) { hits.push_back(h); };
    shots.fire(glm::vec3(0.0f, 2.0f, 0.0f), glm::normalize(glm::vec3(0.0f, -1.0f, -1.0f)) * 850.0f, kke::Projectiles::rifle());
    for (int i = 0; i < 10; ++i) shots.step(1.0f / 60.0f);
    ASSERT_EQ(hits.size(), 1u);
    EXPECT_TRUE(hits[0].stopped);
    EXPECT_FALSE(hits[0].through);
    EXPECT_NEAR(hits[0].point.y, 0.0f, 1e-3f);
}

TEST(Locomotion, ATeleportUnderTheGroundComesUpOntoItAndOneUnderATableStaysOnTheFloor) {
    kke::RigidWorld w(single());
    // A hill: a box whose top is at 1.2 m (its faces seen from inside are back faces).
    kke::RigidWorld::BodyDesc hill;
    hill.motion = kke::RigidWorld::Motion::Static;
    hill.halfExtents = glm::vec3(5.0f, 0.6f, 5.0f);
    hill.position = glm::vec3(0.0f, 0.6f, 0.0f);
    w.add(hill);
    // A floor and a table top over it, further on.
    kke::RigidWorld::BodyDesc floor = hill;
    floor.halfExtents = glm::vec3(5.0f, 0.5f, 5.0f);
    floor.position = glm::vec3(20.0f, -0.5f, 0.0f);
    w.add(floor);
    kke::RigidWorld::BodyDesc table = hill;
    table.halfExtents = glm::vec3(0.8f, 0.03f, 0.5f);
    table.position = glm::vec3(20.0f, 0.8f, 0.0f);
    w.add(table);
    kke::RigidWorld::CharacterDesc cd;
    cd.position = glm::vec3(20.0f, 0.05f, 3.0f);
    const kke::RigidWorld::CharacterId id = w.addCharacter(cd);
    kke::Locomotion loco(w, id);
    loco.teleport(glm::vec3(0.0f, 0.1f, 0.0f)); // a script's fixed height, under the hill's top
    EXPECT_NEAR(w.characterPosition(id).y, 1.22f, 0.03f);
    loco.teleport(glm::vec3(20.0f, 0.05f, 0.0f)); // under the table: stays on the floor
    EXPECT_NEAR(w.characterPosition(id).y, 0.05f, 0.03f);
}
