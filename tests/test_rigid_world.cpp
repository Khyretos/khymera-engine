#include "khy/RigidWorld.h"
#include "khy/ShapeFit.h"
#include "khy/Steps.h"
#include "khy/Terrain.h"
#include "GridAt.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <span>
#include <vector>
#include <utility>

namespace {
khy::RigidWorld::BodyId ground(khy::RigidWorld& w) {
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(50.0f, 0.5f, 50.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    return w.add(g);
}
khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0; // deterministic, and the 1-core floor
    return s;
}
} // namespace

TEST(RigidWorld, BoxFallsAndRestsOnTheGround) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.5f);
    d.position = glm::vec3(0.0f, 5.0f, 0.0f);
    auto box = w.add(d);
    ASSERT_NE(box, khy::RigidWorld::kNoBody);
    for (int i = 0; i < 240; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(box).y, 0.5f, 0.05f);
    EXPECT_LT(glm::length(w.velocity(box)), 0.05f);
    auto contacts = w.takeContacts();
    EXPECT_FALSE(contacts.empty()); // the landing was reported
}

// U4b: a box made smaller or bigger after it is made: the shape physics sees follows (a rest height, a ray's hit), the mass follows the
// volume, and a ball or a body that is not there is refused.
TEST(RigidWorld, ABoxCanBeResizedAfterItIsMade) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.5f);
    d.position = glm::vec3(0.0f, 0.5f, 0.0f);
    auto box = w.add(d);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(box).y, 0.5f, 0.05f);
    EXPECT_TRUE(w.setBoxHalfExtents(box, glm::vec3(0.5f, 1.0f, 0.5f))); // twice as high
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(box).y, 1.0f, 0.1f) << "it rests on the ground by its new height";
    const khy::RigidWorld::RayHit hit = w.raycast(glm::vec3(3.0f, 1.0f, 0.0f), glm::vec3(-1.0f, 0.0f, 0.0f), 10.0f);
    ASSERT_TRUE(hit.hit);
    EXPECT_NEAR(hit.distance, 2.5f, 0.1f) << "a ray from the side meets its face at x = 0.5";
    EXPECT_FALSE(w.setBoxHalfExtents(khy::RigidWorld::kNoBody, glm::vec3(1.0f)));
    khy::RigidWorld::BodyDesc ball;
    ball.shape = khy::RigidWorld::Shape::Sphere;
    ball.radius = 0.3f;
    ball.position = glm::vec3(5.0f, 1.0f, 0.0f);
    EXPECT_FALSE(w.setBoxHalfExtents(w.add(ball), glm::vec3(1.0f))) << "a ball is not a box";
}

// Make from the mesh (task 183): the hulls of fitted parts glue into one body that lands on the ground by its own shape.
TEST(RigidWorld, FittedPartsMakeOneBodyThatRestsOnItsLongestSide) {
    khy::RigidWorld w(single());
    ground(w);
    // An L: a long low bar and a tall post at one end, as fitted parts.
    khy::shapefit::Frustum bar;
    bar.centre = glm::vec3(0.0f, 0.25f, 0.0f);
    bar.half = glm::vec3(1.5f, 0.25f, 0.25f);
    khy::shapefit::Frustum post;
    post.centre = glm::vec3(1.25f, 1.25f, 0.0f);
    post.half = glm::vec3(0.25f, 0.75f, 0.25f);
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::Compound;
    d.parts = { khy::shapefit::hullPoints(bar), khy::shapefit::hullPoints(post) };
    d.position = glm::vec3(0.0f, 3.0f, 0.0f);
    d.mass = 5.0f;
    const auto id = w.add(d);
    ASSERT_NE(id, khy::RigidWorld::kNoBody);
    for (int i = 0; i < 300; ++i) w.step(1.0f / 60.0f);
    EXPECT_LT(glm::length(w.velocity(id)), 0.2f) << "it came to rest";
    EXPECT_LT(w.position(id).y, 1.3f) << "it fell onto the ground";
    // A ray from the side at the post's height meets the post, not empty air.
    const khy::RigidWorld::RayHit hit = w.raycast(glm::vec3(10.0f, w.position(id).y, w.position(id).z), glm::vec3(-1.0f, 0.0f, 0.0f), 20.0f);
    EXPECT_TRUE(hit.hit);
}

TEST(RigidWorld, ABallCanBeResizedAfterItIsMade) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::BodyDesc ball;
    ball.shape = khy::RigidWorld::Shape::Sphere;
    ball.radius = 0.5f;
    ball.position = glm::vec3(0.0f, 0.5f, 0.0f);
    const auto id = w.add(ball);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(id).y, 0.5f, 0.05f);
    EXPECT_TRUE(w.setSphereRadius(id, 1.5f));
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(id).y, 1.5f, 0.15f) << "it rests on the ground by its new radius";
    EXPECT_FALSE(w.setSphereRadius(khy::RigidWorld::kNoBody, 1.0f));
    khy::RigidWorld::BodyDesc box;
    box.halfExtents = glm::vec3(0.5f);
    box.position = glm::vec3(5.0f, 1.0f, 0.0f);
    EXPECT_FALSE(w.setSphereRadius(w.add(box), 1.0f)) << "a box is not a ball";
}

// Taking a level down (task 162d): many bodies removed in one call, repeats and unknown ids
// skipped, the others left alone.
TEST(RigidWorld, ManyBodiesGoInOneCall) {
    khy::RigidWorld w(single());
    const auto floor = ground(w);
    std::vector<khy::RigidWorld::BodyId> walls;
    for (int i = 0; i < 600; ++i) {
        khy::RigidWorld::BodyDesc d;
        d.motion = khy::RigidWorld::Motion::Static;
        d.halfExtents = glm::vec3(0.5f, 2.0f, 0.5f);
        d.position = glm::vec3(float(i % 30) - 15.0f, 2.0f, float(i / 30) - 10.0f);
        walls.push_back(w.add(d));
    }
    ASSERT_EQ(w.bodyCount(), 601u);
    std::vector<khy::RigidWorld::BodyId> gone(walls.begin(), walls.begin() + 400);
    gone.push_back(walls[3]);               // a repeat
    gone.push_back(khy::RigidWorld::kNoBody); // nothing
    w.remove(std::span<const khy::RigidWorld::BodyId>(gone));
    EXPECT_EQ(w.bodyCount(), 201u);
    w.remove(std::span<const khy::RigidWorld::BodyId>(gone)); // already gone: nothing happens
    EXPECT_EQ(w.bodyCount(), 201u);
    // What stays still collides: a ray down through a kept wall hits its top.
    const glm::vec3 kept = glm::vec3(float(450 % 30) - 15.0f, 10.0f, float(450 / 30) - 10.0f);
    const auto hit = w.raycast(kept, glm::vec3(0, -1, 0), 20.0f);
    ASSERT_TRUE(hit.hit);
    EXPECT_NEAR(hit.point.y, 4.0f, 0.05f);
    // And where a wall went, the ray reaches the floor.
    const glm::vec3 removed = glm::vec3(float(10 % 30) - 15.0f, 10.0f, float(10 / 30) - 10.0f);
    const auto floorHit = w.raycast(removed, glm::vec3(0, -1, 0), 20.0f);
    ASSERT_TRUE(floorHit.hit);
    EXPECT_EQ(floorHit.body, floor);
}

TEST(RigidWorld, RaycastHitsTheGround) {
    khy::RigidWorld w(single());
    auto g = ground(w);
    auto hit = w.raycast(glm::vec3(1.0f, 10.0f, 2.0f), glm::vec3(0.0f, -1.0f, 0.0f), 100.0f);
    ASSERT_TRUE(hit.hit);
    EXPECT_EQ(hit.body, g);
    EXPECT_NEAR(hit.point.y, 0.0f, 1e-3f);
    EXPECT_NEAR(hit.normal.y, 1.0f, 1e-3f);
    EXPECT_FALSE(w.raycast(glm::vec3(0.0f, 10.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 100.0f).hit);
}

TEST(RigidWorld, StaticTriangleMeshCollides) {
    khy::RigidWorld w(single());
    khy::RigidWorld::BodyDesc m;
    m.shape = khy::RigidWorld::Shape::Mesh;
    m.motion = khy::RigidWorld::Motion::Static;
    m.points = { { -5, 0, -5 }, { 5, 0, -5 }, { 5, 0, 5 }, { -5, 0, 5 } };
    m.indices = { 0, 2, 1, 0, 3, 2 };
    w.add(m);
    khy::RigidWorld::BodyDesc s;
    s.shape = khy::RigidWorld::Shape::Sphere;
    s.radius = 0.25f;
    s.position = glm::vec3(0.0f, 3.0f, 0.0f);
    auto ball = w.add(s);
    for (int i = 0; i < 240; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(ball).y, 0.25f, 0.05f);
}

TEST(RigidWorld, TerrainHeightFieldMatchesTheTerrain) {
    khy::RigidWorld w(single());
    khy::Terrain t(64.0f, 65, glm::vec3(0.0f, 1.0f, 0.0f));
    khy::Terrain::Noise n;
    n.seed = 3;
    n.height = 12.0f;
    t.generate(n);
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::HeightField;
    d.motion = khy::RigidWorld::Motion::Static;
    d.heights = t.heights();
    d.heightSamples = uint32_t(t.samples());
    d.heightSpacing = t.spacing();
    d.position = t.corner();
    ASSERT_NE(w.add(d), khy::RigidWorld::kNoBody);
    // Rays land where Terrain::heightAt says, to a couple of centimetres (heights are packed).
    for (glm::vec2 p : {glm::vec2(0.3f, 0.7f), glm::vec2(-20.1f, 13.6f), glm::vec2(25.5f, -30.2f), glm::vec2(-7.77f, -7.2f)}) {
        const auto hit = w.raycast(glm::vec3(p.x, 50.0f, p.y), glm::vec3(0.0f, -1.0f, 0.0f), 100.0f);
        ASSERT_TRUE(hit.hit) << p.x << "," << p.y;
        EXPECT_NEAR(hit.point.y, t.heightAt(p.x, p.y), 0.03f) << p.x << "," << p.y;
    }
    // A ball comes to rest on it.
    khy::RigidWorld::BodyDesc s;
    s.shape = khy::RigidWorld::Shape::Sphere;
    s.radius = 0.5f;
    s.position = glm::vec3(0.0f, 30.0f, 0.0f);
    const auto ball = w.add(s);
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    const glm::vec3 at = w.position(ball);
    EXPECT_GT(at.y, t.heightAt(at.x, at.z) - 0.1f);
    // Moving height fields and wrong sizes are refused.
    d.motion = khy::RigidWorld::Motion::Dynamic;
    EXPECT_EQ(w.add(d), khy::RigidWorld::kNoBody);
    d.motion = khy::RigidWorld::Motion::Static;
    d.heightSamples = 10;
    EXPECT_EQ(w.add(d), khy::RigidWorld::kNoBody);
}

TEST(RigidWorld, ThingsFallThroughATerrainHole) {
    khy::RigidWorld w(single());
    khy::Terrain t(32.0f, 33); // flat at 0
    t.hole(glm::vec3(5.0f, 0.0f, 5.0f), 2.0f);
    khy::RigidWorld::BodyDesc d;
    d.shape = khy::RigidWorld::Shape::HeightField;
    d.motion = khy::RigidWorld::Motion::Static;
    d.heights = t.collisionHeights();
    d.heightSamples = uint32_t(t.samples());
    d.heightSpacing = t.spacing();
    d.position = t.corner();
    ASSERT_NE(w.add(d), khy::RigidWorld::kNoBody);
    // Rays miss where Terrain::isHole says there's no ground, and hit elsewhere.
    // (Off the cells' diagonals, where the triangle either side would do.)
    for (const float x : khy::stepsBelow<float>(0.2f, 10.0f, 0.5f))
        for (const float z : khy::stepsBelow<float>(0.35f, 10.0f, 0.5f)) {
            const auto hit = w.raycast(glm::vec3(x, 5.0f, z), glm::vec3(0.0f, -1.0f, 0.0f), 10.0f);
            EXPECT_EQ(hit.hit, !t.isHole(x, z)) << x << "," << z;
        }
    // A ball dropped over the hole falls through; one beside it stays up.
    khy::RigidWorld::BodyDesc s;
    s.shape = khy::RigidWorld::Shape::Sphere;
    s.radius = 0.3f;
    s.position = glm::vec3(5.0f, 3.0f, 5.0f);
    const auto in = w.add(s);
    s.position = glm::vec3(-8.0f, 3.0f, -8.0f);
    const auto beside = w.add(s);
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    EXPECT_LT(w.position(in).y, -2.0f);
    EXPECT_NEAR(w.position(beside).y, 0.3f, 0.05f);
}

TEST(RigidWorld, CharacterWalksJumpsAndClimbsAStep) {
    khy::RigidWorld w(single());
    ground(w);
    // A 0.25 m step at x = 3.
    khy::RigidWorld::BodyDesc step;
    step.motion = khy::RigidWorld::Motion::Static;
    step.halfExtents = glm::vec3(2.0f, 0.125f, 2.0f);
    step.position = glm::vec3(5.0f, 0.125f, 0.0f);
    w.add(step);
    khy::RigidWorld::CharacterDesc cd;
    cd.position = glm::vec3(0.0f, 0.05f, 0.0f);
    auto ch = w.addCharacter(cd);
    for (int i = 0; i < 30; ++i) w.step(1.0f / 60.0f);
    EXPECT_TRUE(w.characterOnGround(ch));
    // Walk +x at 3 m/s for 2 s: up onto the step.
    khy::RigidWorld::CharacterInput in;
    in.move = glm::vec3(3.0f, 0.0f, 0.0f);
    for (int i = 0; i < 120; ++i) { w.setCharacterInput(ch, in); w.step(1.0f / 60.0f); }
    glm::vec3 p = w.characterPosition(ch);
    EXPECT_GT(p.x, 4.0f);
    EXPECT_NEAR(p.y, 0.25f, 0.06f); // standing on the step
    // Jump.
    in.move = glm::vec3(0.0f);
    in.jump = true;
    w.setCharacterInput(ch, in);
    w.step(1.0f / 60.0f);
    float peak = 0.0f;
    in.jump = false;
    for (int i = 0; i < 60; ++i) { w.setCharacterInput(ch, in); w.step(1.0f / 60.0f); peak = std::max(peak, w.characterPosition(ch).y); }
    EXPECT_GT(peak, 1.0f);
    EXPECT_TRUE(w.characterOnGround(ch));
}

// Task 181b: co-op players' bodies (CharacterDesc::solidToCharacters) never pass through each other,
// and one that starts inside another is pushed out. Characters that don't ask still pass through
// (crowds, replayed inputs).
TEST(RigidWorld, SolidCharactersNeverPassThroughEachOther) {
    auto run = [](bool solid, float startGap) {
        khy::RigidWorld w(single());
        ground(w);
        khy::RigidWorld::CharacterDesc cd;
        cd.solidToCharacters = solid;
        cd.position = glm::vec3(0.0f, 0.05f, 0.0f);
        auto a = w.addCharacter(cd);
        cd.position = glm::vec3(startGap, 0.05f, 0.0f);
        auto b = w.addCharacter(cd);
        for (int i = 0; i < 20; ++i) w.step(1.0f / 60.0f);
        // Walk toward each other for 2 s at 2 m/s: each would end 4 m past where it started.
        khy::RigidWorld::CharacterInput ia, ib;
        ia.move = glm::vec3(2.0f, 0.0f, 0.0f);
        ib.move = glm::vec3(-2.0f, 0.0f, 0.0f);
        float closest = 99.0f;
        for (int i = 0; i < 120; ++i) {
            w.setCharacterInput(a, ia);
            w.setCharacterInput(b, ib);
            w.step(1.0f / 60.0f);
            if (i >= 30) closest = std::min(closest, std::abs(w.characterPosition(b).x - w.characterPosition(a).x));
        }
        return std::make_pair(closest, w.characterPosition(b).x - w.characterPosition(a).x);
    };
    // Solid, 3 m apart: they meet and stop, capsules touching (2 x 0.3 m), never swapping sides.
    const auto [closest, gap] = run(true, 3.0f);
    EXPECT_GT(closest, 0.55f);
    EXPECT_GT(gap, 0.0f);
    // Solid, starting inside each other (0.1 m apart): pushed out within half a second, then held apart.
    const auto [closest2, gap2] = run(true, 0.1f);
    EXPECT_GT(closest2, 0.5f);
    EXPECT_GT(gap2, 0.0f);
    // Not solid: they walk through each other.
    const auto [closest3, gap3] = run(false, 3.0f);
    EXPECT_LT(gap3, -1.0f);
    (void)closest3;
}

// Row 82 round 2: a kinematic character placed by hand each frame (another machine's player) keeps the velocity it is given
// through the steps: a body's IK reads it to know the character runs (Climb Race set none: its remote runners were taken for
// standing, feet held as the body slid on, legs in splits).
TEST(RigidWorld, AKinematicCharacterKeepsTheVelocityItIsGiven) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::CharacterDesc cd;
    cd.position = glm::vec3(0.0f, 0.05f, 0.0f);
    auto a = w.addCharacter(cd);
    w.setCharacterKinematic(a, true);
    for (int i = 1; i <= 30; ++i) {
        w.moveCharacter(a, glm::vec3(0.1f * float(i), 0.05f, 0.0f)); // 6 m/s at 60 Hz
        w.setCharacterVelocity(a, glm::vec3(6.0f, 0.0f, 0.0f));
        w.step(1.0f / 60.0f);
    }
    EXPECT_NEAR(w.characterVelocity(a).x, 6.0f, 1e-4f);
    EXPECT_NEAR(w.characterPosition(a).x, 3.0f, 1e-3f); // where it was put, not moved on by the velocity
    // Moved alone, it keeps whatever it had (here 6 m/s; in the line-up nothing): the caller must give it one.
    w.moveCharacter(a, glm::vec3(3.1f, 0.05f, 0.0f));
    w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.characterVelocity(a).x, 6.0f, 1e-4f);
}

TEST(RigidWorld, RemovingASolidCharacterLetsTheOthersThrough) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::CharacterDesc cd;
    cd.solidToCharacters = true;
    cd.position = glm::vec3(0.0f, 0.05f, 0.0f);
    auto a = w.addCharacter(cd);
    cd.position = glm::vec3(2.0f, 0.05f, 0.0f);
    auto b = w.addCharacter(cd);
    w.removeCharacter(b);
    khy::RigidWorld::CharacterInput in;
    in.move = glm::vec3(2.0f, 0.0f, 0.0f);
    for (int i = 0; i < 120; ++i) { w.setCharacterInput(a, in); w.step(1.0f / 60.0f); }
    EXPECT_GT(w.characterPosition(a).x, 3.0f); // nothing left where b stood
}

TEST(RigidWorld, CrouchingFitsUnderALowCeilingAndStandingUpThereIsRefused) {
    khy::RigidWorld w(single());
    ground(w);
    // A beam from 1.3 m up, over x = 2..4: a 1.8 m capsule can't pass.
    khy::RigidWorld::BodyDesc beam;
    beam.motion = khy::RigidWorld::Motion::Static;
    beam.halfExtents = glm::vec3(1.0f, 0.2f, 2.0f);
    beam.position = glm::vec3(3.0f, 1.5f, 0.0f);
    w.add(beam);
    auto walk = [&](khy::RigidWorld::CharacterId ch) {
        khy::RigidWorld::CharacterInput in;
        in.move = glm::vec3(3.0f, 0.0f, 0.0f);
        for (int i = 0; i < 60; ++i) { w.setCharacterInput(ch, in); w.step(1.0f / 60.0f); }
        in.move = glm::vec3(0.0f);
        w.setCharacterInput(ch, in);
        return w.characterPosition(ch).x;
    };
    khy::RigidWorld::CharacterDesc cd;
    cd.position = glm::vec3(0.0f, 0.05f, 0.0f);
    auto standing = w.addCharacter(cd);
    EXPECT_LT(walk(standing), 2.0f); // blocked by the beam
    w.removeCharacter(standing);

    auto ch = w.addCharacter(cd);
    ASSERT_TRUE(w.setCharacterHeight(ch, 1.0f));
    EXPECT_FLOAT_EQ(w.characterHeight(ch), 1.0f);
    const float x = walk(ch);
    EXPECT_GT(x, 2.5f);
    EXPECT_LT(x, 3.5f); // under the beam now
    EXPECT_FALSE(w.setCharacterHeight(ch, 1.8f)); // no room to stand
    EXPECT_FLOAT_EQ(w.characterHeight(ch), 1.0f);
    // Walk out, then standing works.
    walk(ch);
    EXPECT_TRUE(w.setCharacterHeight(ch, 1.8f));
}

TEST(RigidWorld, CharacterPushesADynamicBox) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.3f);
    d.density = 100.0f; // a light crate
    d.position = glm::vec3(1.2f, 0.3f, 0.0f);
    auto crate = w.add(d);
    khy::RigidWorld::CharacterDesc cd;
    cd.position = glm::vec3(0.0f, 0.02f, 0.0f);
    auto ch = w.addCharacter(cd);
    khy::RigidWorld::CharacterInput in;
    in.move = glm::vec3(2.0f, 0.0f, 0.0f);
    for (int i = 0; i < 120; ++i) { w.setCharacterInput(ch, in); w.step(1.0f / 60.0f); }
    EXPECT_GT(w.position(crate).x, 1.6f);
}

// CB 2026-11-26 (Kees: "the rocks never reacted to the player"): a stone under the step height used to be walked
// onto and lie still. A light one the legs walk into is kicked along; a heavy one is still stepped onto.
TEST(RigidWorld, CharacterKicksALightStoneAndStepsOnAHeavyOne) {
    auto walkInto = [](float half, float density) {
        khy::RigidWorld w(single());
        ground(w);
        khy::RigidWorld::BodyDesc d;
        d.halfExtents = glm::vec3(half);
        d.density = density;
        d.position = glm::vec3(1.0f, half, 0.0f);
        auto stone = w.add(d);
        for (int i = 0; i < 30; ++i) w.step(1.0f / 60.0f);
        khy::RigidWorld::CharacterDesc cd;
        cd.position = glm::vec3(0.0f, 0.02f, 0.0f);
        auto ch = w.addCharacter(cd);
        khy::RigidWorld::CharacterInput in;
        in.move = glm::vec3(1.5f, 0.0f, 0.0f);
        for (int i = 0; i < 60; ++i) { w.setCharacterInput(ch, in); w.step(1.0f / 60.0f); }
        return w.position(stone).x - 1.0f;
    };
    const float light = walkInto(0.08f, 2400.0f); // a 10 kg stone, 16 cm across
    const float heavy = walkInto(0.15f, 2400.0f); // a 65 kg block, 30 cm across
    std::printf("[ kick ] light stone moved %.2f m, heavy block %.2f m\n", double(light), double(heavy));
    EXPECT_GT(light, 0.3f) << "the light stone is kicked along the walk";
    EXPECT_LT(heavy, 0.2f) << "the heavy block is stepped onto, not kicked";
}

// G540 (Kees 13 Dec: "he stumbles a lot upon the small pieces ... I don't even know why he kicks pieces away. Big pieces are
// stepped over or on, smaller pieces can be kicked away"): with passMass a row of small stones in the way neither slows the
// walk nor lifts the capsule. The feet kick them along and aside (passKick 1, r3) or only push them along the ground
// (passKick 0, none thrown up). A big block is still stepped onto.
TEST(RigidWorld, ACharacterWalksThroughSmallStonesAndStepsOntoABigBlock) {
    struct Walk { float slowest = 1e9f, rise = 0.0f, highest = 0.0f, stoneTop = 0.0f, moved = 0.0f; };
    auto walk = [](float passMass, float half, int stones, float kick = 1.0f) {
        khy::RigidWorld w(single());
        ground(w);
        std::vector<khy::RigidWorld::BodyId> ids;
        for (int i = 0; i < stones; ++i) {
            khy::RigidWorld::BodyDesc d;
            d.halfExtents = glm::vec3(half, half * 0.7f, half);
            d.density = 2400.0f;
            d.position = glm::vec3(1.0f + 0.35f * float(i), half * 0.7f, (i % 2 ? 0.08f : -0.08f));
            ids.push_back(w.add(d));
        }
        for (int i = 0; i < 30; ++i) w.step(1.0f / 60.0f);
        khy::RigidWorld::CharacterDesc cd;
        cd.position = glm::vec3(0.0f, 0.02f, 0.0f);
        cd.passMass = passMass;
        cd.passKick = kick;
        auto ch = w.addCharacter(cd);
        khy::RigidWorld::CharacterInput in;
        in.move = glm::vec3(1.5f, 0.0f, 0.0f);
        Walk r;
        glm::vec3 last = w.characterPosition(ch);
        for (int i = 0; i < 150; ++i) {
            w.setCharacterInput(ch, in);
            w.step(1.0f / 60.0f);
            const glm::vec3 p = w.characterPosition(ch);
            if (i > 20 && p.x < 1.0f + 0.35f * float(stones)) r.slowest = std::min(r.slowest, (p.x - last.x) * 60.0f);
            r.rise = std::max(r.rise, p.y - last.y);
            r.highest = std::max(r.highest, p.y);
            last = p;
            for (auto id : ids) r.stoneTop = std::max(r.stoneTop, w.position(id).y);
        }
        for (size_t k = 0; k < ids.size(); ++k) {
            const glm::vec3 at = w.position(ids[k]);
            r.moved = std::max(r.moved, glm::length(glm::vec2(at.x - (1.0f + 0.35f * float(k)), at.z - (k % 2 ? 0.08f : -0.08f))));
        }
        return r;
    };
    const Walk through = walk(6.0f, 0.06f, 8, 0.0f), kicked = walk(6.0f, 0.06f, 8), solid = walk(0.0f, 0.06f, 8), block = walk(6.0f, 0.15f, 1);
    std::printf("[ rubble pass ] small stones: slowest %.2f m/s kicked, %.2f pushed (solid %.2f), most rise in a step %.1f / %.1f cm (solid %.1f), "
                "stones up to %.2f / %.2f m, moved up to %.2f / %.2f m; big block: capsule up to %.2f m\n",
                double(kicked.slowest), double(through.slowest), double(solid.slowest), double(kicked.rise * 100.0f), double(through.rise * 100.0f),
                double(solid.rise * 100.0f), double(kicked.stoneTop), double(through.stoneTop), double(kicked.moved), double(through.moved), double(block.highest));
    for (const Walk* r : { &through, &kicked }) {
        EXPECT_GT(r->slowest, 1.5f * 0.85f) << "the stones don't slow the walk";
        EXPECT_LT(r->rise, 0.01f) << "nor lift the capsule";
    }
    EXPECT_LT(through.stoneTop, 0.2f) << "pushed, none is thrown up";
    EXPECT_GT(through.moved, 0.1f) << "the feet push them aside";
    EXPECT_GT(kicked.moved, through.moved) << "kicked, they go further";
    EXPECT_GT(kicked.moved, 0.5f);
    EXPECT_LT(kicked.stoneTop, 0.35f) << "kicked with a low hop, not launched (G540 r4: the lift was added every step in touch)";
    EXPECT_LT(solid.slowest, through.slowest) << "solid, they held the walk back";
    EXPECT_GT(block.highest, 0.15f) << "a big block is still stepped onto";
}

// Kees 2026-11-30 (Kreative Destruction: "launched infinitely far away to the top because I hit like a piece"): standing on a
// loose piece that spins, the player took the piece's speed under its feet (Jolt's ground velocity) and was flung. A loose
// piece carries the player at a walk's pace at most; a moving platform (kinematic) still carries it at its own speed.
TEST(RigidWorld, ASpinningLoosePieceDoesNotFlingThePlayer) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(1.0f, 0.1f, 1.0f);
    d.density = 2400.0f; // a 960 kg slab
    d.position = glm::vec3(0.0f, 0.1f, 0.0f);
    auto slab = w.add(d);
    for (int i = 0; i < 30; ++i) w.step(1.0f / 60.0f);
    khy::RigidWorld::CharacterDesc cd;
    cd.position = glm::vec3(0.6f, 0.22f, 0.0f);
    auto ch = w.addCharacter(cd);
    khy::RigidWorld::CharacterInput in;
    for (int i = 0; i < 20; ++i) { w.setCharacterInput(ch, in); w.step(1.0f / 60.0f); }
    float fastest = 0.0f;
    for (int i = 0; i < 30; ++i) {
        w.setAngularVelocity(slab, glm::vec3(0.0f, 15.0f, 0.0f)); // 9 m/s under the feet
        w.setCharacterInput(ch, in);
        w.step(1.0f / 60.0f);
        fastest = std::max(fastest, glm::length(w.characterVelocity(ch)));
    }
    std::printf("[ carry ] fastest the player went on the spinning slab: %.2f m/s\n", double(fastest));
    EXPECT_LT(fastest, 3.0f) << "a loose piece carries the player at a walk at most";
}

// A network client's view of the server's crates: kinematic, they hold
// still (no gravity), push what's in their way, and fall again once
// handed back to the local simulation.
TEST(RigidWorld, BodiesSwitchBetweenDynamicAndKinematic) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.3f);
    d.position = glm::vec3(0.0f, 2.0f, 0.0f);
    auto held = w.add(d);
    d.position = glm::vec3(1.0f, 0.3f, 0.0f);
    d.density = 100.0f;
    auto crate = w.add(d);
    w.setMotion(held, khy::RigidWorld::Motion::Kinematic);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(held).y, 2.0f, 1e-3f); // no gravity while kinematic
    w.setTransform(held, glm::vec3(0.0f, 0.3f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    for (int i = 1; i <= 60; ++i) {
        w.moveKinematic(held, glm::vec3(0.02f * static_cast<float>(i), 0.3f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f / 60.0f);
        w.step(1.0f / 60.0f);
    }
    EXPECT_GT(w.position(crate).x, 1.5f); // pushed out of the way
    w.setMotion(held, khy::RigidWorld::Motion::Dynamic);
    w.setTransform(held, glm::vec3(-3.0f, 2.0f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(held).y, 0.3f, 0.05f); // simulated again: it fell
}

TEST(RigidWorld, ManyBodiesSleepWhenSettled) {
    khy::RigidWorld w(single());
    ground(w);
    for (int i = 0; i < 100; ++i) {
        khy::RigidWorld::BodyDesc d;
        d.halfExtents = glm::vec3(0.25f);
        const glm::vec2 cell = khy::test::gridAt(i, 10);
        d.position = glm::vec3(cell.x * 1.2f - 6.0f, 1.0f + 0.1f * static_cast<float>(i % 3), cell.y * 1.2f - 6.0f);
        w.add(d);
    }
    for (int i = 0; i < 600; ++i) w.step(1.0f / 60.0f);
    EXPECT_EQ(w.bodyCount(), 101u);
    EXPECT_LT(w.activeBodyCount(), 10u); // settled piles sleep
}

// The scaling claim in docs/SCALING.md: rigid bodies cost microseconds each.
// 1,000 boxes raining down, one thread: the busiest step stays well
// inside a 60 Hz frame. (Generous bound: CI machines vary.)
TEST(RigidWorld, AThousandFallingBoxesFitAFrameOnOneThread) {
    khy::RigidWorld w(single());
    ground(w);
    for (int i = 0; i < 1000; ++i) {
        khy::RigidWorld::BodyDesc d;
        d.halfExtents = glm::vec3(0.2f);
        const glm::vec2 cell = khy::test::gridAt(i, 32);
        d.position = glm::vec3(cell.x * 0.6f - 9.6f, 2.0f + cell.y * 0.5f, static_cast<float>((i * 7) % 13) * 0.5f - 3.0f);
        w.add(d);
    }
    double worst = 0.0, total = 0.0;
    for (int i = 0; i < 180; ++i) {
        w.step(1.0f / 60.0f);
        worst = std::max(worst, w.lastStepMs());
        total += w.lastStepMs();
    }
    std::printf("1000 boxes, 1 thread: avg %.2f ms, worst %.2f ms per step\n", total / 180.0, worst);
    EXPECT_LT(total / 180.0, 16.0);
}

TEST(RigidWorld, StaticTrianglesAreTheLevelsCollision) {
    khy::RigidWorld w(single());
    ground(w); // a box: 12 triangles
    khy::RigidWorld::BodyDesc crate;
    crate.halfExtents = glm::vec3(0.5f);
    crate.position = glm::vec3(0.0f, 3.0f, 0.0f); // dynamic: not part of the level
    w.add(crate);
    khy::RigidWorld::BodyDesc proxy = crate;
    proxy.motion = khy::RigidWorld::Motion::Static;
    proxy.clothOnly = true; // seen only by cloth: not the level either
    w.add(proxy);
    std::vector<glm::vec3> v;
    std::vector<uint32_t> idx;
    EXPECT_EQ(w.staticTriangles(v, idx), 12u);
    ASSERT_EQ(idx.size(), 36u);
    ASSERT_EQ(v.size(), 36u);
    // World space, and wound counter-clockwise seen from outside: the top
    // faces' normals point up (what Recast takes as walkable).
    int up = 0;
    for (size_t t = 0; t < idx.size(); t += 3) {
        const glm::vec3 a = v[idx[t]], b = v[idx[t + 1]], c = v[idx[t + 2]];
        const glm::vec3 n = glm::cross(b - a, c - a);
        if (std::abs(a.y) < 1e-3f && std::abs(b.y) < 1e-3f && std::abs(c.y) < 1e-3f) {
            EXPECT_GT(n.y, 0.0f);
            ++up;
        }
        for (const glm::vec3& p : { a, b, c }) EXPECT_LE(std::abs(p.x), 50.0f + 1e-3f);
    }
    EXPECT_EQ(up, 2);
    // A cap is kept.
    v.clear();
    idx.clear();
    EXPECT_EQ(w.staticTriangles(v, idx, 5), 5u);
}

TEST(RigidWorld, AStaticBallAndCapsuleHaveNoHoles) {
    // GCC 16 for Windows gave many of a ball's triangles wrong corners at -O3 (the root CMakeLists.txt has the switch
    // against it). In a closed surface every triangle's edge is also its neighbour's, the other way round.
    for (const khy::RigidWorld::Shape shape : { khy::RigidWorld::Shape::Sphere, khy::RigidWorld::Shape::Capsule }) {
        khy::RigidWorld w(single());
        khy::RigidWorld::BodyDesc d;
        d.shape = shape;
        d.motion = khy::RigidWorld::Motion::Static;
        d.radius = 0.45f;
        w.add(d);
        std::vector<glm::vec3> v;
        std::vector<uint32_t> idx;
        ASSERT_GT(w.staticTriangles(v, idx), 100u);
        auto same = [&](size_t a, size_t b) { return glm::length(v[idx[a]] - v[idx[b]]) < 1e-3f; };
        auto next = [](size_t corner) { return corner % 3 == 2 ? corner - 2 : corner + 1; };
        size_t open = 0;
        for (size_t a = 0; a < idx.size(); ++a) {
            size_t neighbours = 0;
            for (size_t b = 0; b < idx.size(); ++b) neighbours += same(a, next(b)) && same(next(a), b);
            open += neighbours != 1;
        }
        EXPECT_EQ(open, 0u) << "of " << idx.size() << " edges, " << (shape == khy::RigidWorld::Shape::Sphere ? "ball" : "capsule");
    }
}

TEST(RigidWorld, StaticTrianglesOfACompoundBodyAreItsPartsTriangles) {
    // Chaos Buddies' walls are compound statics; asking a compound shape for triangles directly asserts in Jolt.
    khy::RigidWorld w(single());
    khy::RigidWorld::BodyDesc wall;
    wall.shape = khy::RigidWorld::Shape::Compound;
    wall.motion = khy::RigidWorld::Motion::Static;
    wall.position = glm::vec3(10.0f, 0.0f, 0.0f);
    auto box = [](float x) {
        std::vector<glm::vec3> pts;
        pts.reserve(8);
        for (int i = 0; i < 8; ++i) pts.push_back({ x + ((i & 1) ? 0.5f : -0.5f), ((i & 2) ? 0.5f : -0.5f), ((i & 4) ? 0.5f : -0.5f) });
        return pts;
    };
    wall.parts = { box(0.0f), box(2.0f) };
    w.add(wall);
    std::vector<glm::vec3> v;
    std::vector<uint32_t> idx;
    EXPECT_GT(w.staticTriangles(v, idx), 0u);
    ASSERT_FALSE(v.empty());
    for (const glm::vec3& p : v) EXPECT_GT(p.x, 8.0f) << "world space: the body sits at x = 10";
}

TEST(RigidWorld, StateHashFollowsTheSimulationBitForBit) {
    auto build = [](khy::RigidWorld& w) {
        ground(w);
        std::vector<khy::RigidWorld::BodyId> bodies;
        for (int i = 0; i < 8; ++i) {
            khy::RigidWorld::BodyDesc d;
            d.halfExtents = glm::vec3(0.3f);
            d.position = glm::vec3(0.4f * float(i % 3), 1.0f + float(i), 0.3f * float(i % 2));
            bodies.push_back(w.add(d));
        }
        return bodies;
    };
    khy::RigidWorld a(single()), b(single());
    const auto bodiesA = build(a);
    build(b);
    EXPECT_EQ(a.stateHash(), b.stateHash());
    for (int i = 0; i < 120; ++i) {
        a.step(1.0f / 60.0f);
        b.step(1.0f / 60.0f);
        ASSERT_EQ(a.stateHash(), b.stateHash()) << "the same steps, a different hash at step " << i;
    }
    // A push too small to see changes it at once.
    a.addImpulse(bodiesA[3], glm::vec3(0.0f, 1e-4f, 0.0f), a.position(bodiesA[3]));
    a.step(1.0f / 60.0f);
    b.step(1.0f / 60.0f);
    EXPECT_NE(a.stateHash(), b.stateHash());

    // Only moving bodies count: a world with nothing but the ground keeps one hash.
    khy::RigidWorld empty(single());
    ground(empty);
    const uint64_t still = empty.stateHash();
    empty.step(1.0f / 60.0f);
    EXPECT_EQ(empty.stateHash(), still);
}

// ---- Shared shapes (BodyDesc::shareKey, OPTIMIZATION.md #48)

namespace {
// A lopsided wedge: tells rotation, scale and mirroring apart.
void wedge(std::vector<glm::vec3>& pts, std::vector<uint32_t>& idx) {
    pts = { {0, 0, 0}, {2, 0, 0}, {2, 0, 1}, {0, 0, 1}, {0, 1.5f, 0}, {0, 1.5f, 1} };
    idx = { 0, 2, 1, 0, 3, 2,   // bottom
            0, 4, 5, 0, 5, 3,   // back wall (x = 0)
            1, 2, 5, 1, 5, 4,   // slope
            0, 1, 4, 3, 5, 2 }; // the two ends
}
} // namespace

TEST(RigidWorld, SharedMeshIsBuiltOncePerKey) {
    khy::RigidWorld world;
    std::vector<glm::vec3> pts;
    std::vector<uint32_t> idx;
    wedge(pts, idx);
    std::vector<khy::RigidWorld::BodyId> bodies;
    for (int i = 0; i < 50; ++i) {
        khy::RigidWorld::BodyDesc d;
        d.motion = khy::RigidWorld::Motion::Static;
        d.shape = khy::RigidWorld::Shape::Mesh;
        d.shareKey = "wedge";
        if (!world.hasSharedShape(d)) { d.points = pts; d.indices = idx; }
        d.position = glm::vec3(float(i) * 4.0f, 0.0f, 0.0f);
        bodies.push_back(world.add(d));
        ASSERT_NE(bodies.back(), khy::RigidWorld::kNoBody) << i;
    }
    world.optimizeBroadPhase();
    EXPECT_EQ(world.sharedShapeCount(), 1u);
    // Every copy is where it was put: straight down onto the top of its back wall.
    for (int i = 0; i < 50; ++i) {
        const auto hit = world.raycast(glm::vec3(float(i) * 4.0f + 0.01f, 5.0f, 0.5f), glm::vec3(0, -1, 0), 10.0f);
        ASSERT_TRUE(hit.hit) << i;
        EXPECT_EQ(hit.body, bodies[size_t(i)]);
        EXPECT_NEAR(hit.point.y, 1.5f, 0.02f) << i;
    }
    // A moving body with the same key gets a hull of its own kind, not the static mesh.
    khy::RigidWorld::BodyDesc moving;
    moving.shape = khy::RigidWorld::Shape::Mesh;
    moving.shareKey = "wedge";
    EXPECT_FALSE(world.hasSharedShape(moving));
}

// The shared, placed shape must collide exactly like the old world-space copy
// of the triangles, for a turned, stretched and mirrored placement.
TEST(RigidWorld, SharedPlacedMeshMatchesWorldSpaceTriangles) {
    std::vector<glm::vec3> pts;
    std::vector<uint32_t> idx;
    wedge(pts, idx);
    const glm::vec3 pivot(-1.0f, 0.0f, -0.5f);
    for (const glm::vec3 scale : { glm::vec3(1.0f), glm::vec3(2.0f, 1.0f, 0.5f), glm::vec3(-1.5f, 1.0f, 1.0f) }) {
        const float yaw = 37.0f;
        const glm::vec3 pos(3.0f, 0.25f, -2.0f);
        const glm::quat rot = glm::angleAxis(glm::radians(yaw), glm::vec3(0, 1, 0));
        // Old way: every point moved into the world.
        khy::RigidWorld a;
        khy::RigidWorld::BodyDesc wa;
        wa.motion = khy::RigidWorld::Motion::Static;
        wa.shape = khy::RigidWorld::Shape::Mesh;
        for (const glm::vec3& p : pts) wa.points.push_back(pos + rot * (scale * (p + pivot)));
        wa.indices = idx;
        if (scale.x < 0.0f) // a mirror flips the winding; Jolt meshes are one-sided
            for (size_t i = 0; i + 2 < wa.indices.size(); i += 3) std::swap(wa.indices[i + 1], wa.indices[i + 2]);
        ASSERT_NE(a.add(wa), khy::RigidWorld::kNoBody);
        // New way: model-space points (+ pivot), shared, placed.
        khy::RigidWorld b;
        khy::RigidWorld::BodyDesc wb;
        wb.motion = khy::RigidWorld::Motion::Static;
        wb.shape = khy::RigidWorld::Shape::Mesh;
        wb.shareKey = "wedge";
        for (const glm::vec3& p : pts) wb.points.push_back(p + pivot);
        wb.indices = idx;
        wb.position = pos;
        wb.rotation = rot;
        wb.scale = scale;
        ASSERT_NE(b.add(wb), khy::RigidWorld::kNoBody) << scale.x;
        int hits = 0;
        for (const float x : khy::steps<float>(-2.0f, 8.0f, 0.37f))
            for (const float z : khy::steps<float>(-6.0f, 2.0f, 0.41f)) {
                const auto ha = a.raycast(glm::vec3(x, 6.0f, z), glm::vec3(0, -1, 0), 20.0f);
                const auto hb = b.raycast(glm::vec3(x, 6.0f, z), glm::vec3(0, -1, 0), 20.0f);
                ASSERT_EQ(ha.hit, hb.hit) << "scale.x " << scale.x << " at " << x << "," << z;
                if (!ha.hit) continue;
                ++hits;
                EXPECT_NEAR(ha.distance, hb.distance, 1e-3f) << "scale.x " << scale.x << " at " << x << "," << z;
            }
        EXPECT_GT(hits, 8) << scale.x; // the wedge covers a dozen or more of the rays
    }
}

TEST(RigidWorld, SweptCapsuleFindsAThinWallABladeSwingsThrough) {
    khy::RigidWorld w(single());
    // A 4 cm wall at x = 0, from the floor to 3 m, across z -2..2.
    khy::RigidWorld::BodyDesc wall;
    wall.shape = khy::RigidWorld::Shape::Box;
    wall.motion = khy::RigidWorld::Motion::Static;
    wall.halfExtents = glm::vec3(0.02f, 1.5f, 2.0f);
    wall.position = glm::vec3(0.0f, 1.5f, 0.0f);
    const auto id = w.add(wall);
    // A 1 m blade held out along -z, swept sideways and turning a little
    // from x = -0.3 to x = 0.3 in one step: neither pose touches the wall.
    const glm::vec3 hiltA(-0.3f, 1.2f, 0.0f), tipA(-0.3f, 1.2f, -1.0f);
    const glm::vec3 hiltC(0.3f, 1.2f, 0.0f), tipC(0.4f, 1.2f, -1.0f);
    EXPECT_FALSE(w.sweepCapsule(hiltA, tipA, hiltA - glm::vec3(0.4f, 0, 0), tipA - glm::vec3(0.3f, 0, 0), 0.03f, 8).hit); // away from it
    const khy::RigidWorld::ShapeHit h = w.sweepCapsule(hiltA, tipA, hiltC, tipC, 0.03f, 16);
    ASSERT_TRUE(h.hit);
    EXPECT_EQ(h.body, id);
    EXPECT_GT(h.when, 0.0f);
    EXPECT_LT(h.when, 1.0f);
    EXPECT_NEAR(h.point.x, -0.02f, 0.03f); // on the face the blade came from
    EXPECT_LT(h.normal.x, -0.5f);          // out of the wall, back towards the blade
    // One test at each end misses it; the bodies `accept` turns away are passed through.
    EXPECT_FALSE(w.sweepCapsule(hiltA, tipA, hiltC, tipC, 0.03f, 1).hit);
    EXPECT_FALSE(w.sweepCapsule(hiltA, tipA, hiltC, tipC, 0.03f, 16, [](khy::RigidWorld::BodyId, khy::RigidWorld::Motion m) {
                     return m != khy::RigidWorld::Motion::Static;
                 }).hit);
}

// Collision layers (BodyDesc::layers, collidesWith; the Inspector's layer matrix): a box that does not collide with
// the ground's layer falls through it; one on the default layers lands.
TEST(RigidWorld, CollisionLayersLetABoxFallThroughWhatItDoesNotCollideWith) {
    khy::RigidWorld w(single());
    ground(w); // the default layers: on layer 1, collides with all
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.5f);
    d.position = glm::vec3(0.0f, 3.0f, 0.0f);
    const auto lands = w.add(d);
    d.position = glm::vec3(3.0f, 3.0f, 0.0f);
    d.layers = 2u;        // on layer 2
    d.collidesWith = 2u;  // touches only layer 2: not the ground
    const auto falls = w.add(d);
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(lands).y, 0.5f, 0.05f);
    EXPECT_LT(w.position(falls).y, -2.0f);
    EXPECT_TRUE(khy::RigidWorld::layersTouch(1u, ~0u, 1u, ~0u));
    EXPECT_FALSE(khy::RigidWorld::layersTouch(2u, 2u, 1u, ~0u));
    EXPECT_FALSE(khy::RigidWorld::layersTouch(1u, ~0u, 2u, 2u)); // either side says no: no touch
}

// The editor's Inspector changes a body's surface and layers while the game runs (lessons gap G41).
TEST(RigidWorld, SurfaceReadsBackAndALayerChangeLetsItFallThrough) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.5f);
    d.position = glm::vec3(0.0f, 3.0f, 0.0f);
    d.friction = 0.3f;
    d.restitution = 0.2f;
    d.material = 7;
    const auto box = w.add(d);
    khy::RigidWorld::Surface s = w.surface(box);
    EXPECT_NEAR(s.friction, 0.3f, 1e-5f);
    EXPECT_NEAR(s.restitution, 0.2f, 1e-5f);
    EXPECT_EQ(s.material, 7u);
    EXPECT_EQ(s.layers, 1u);
    EXPECT_EQ(s.collidesWith, ~0u);
    s.friction = 0.9f;
    s.restitution = 0.0f;
    s.material = 3;
    s.layers = 2u;
    s.collidesWith = 2u; // no longer touches the ground (layer 1)
    w.setSurface(box, s);
    const khy::RigidWorld::Surface back = w.surface(box);
    EXPECT_NEAR(back.friction, 0.9f, 1e-5f);
    EXPECT_EQ(back.material, 3u);
    EXPECT_EQ(back.layers, 2u);
    EXPECT_EQ(back.collidesWith, 2u);
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);
    EXPECT_LT(w.position(box).y, -2.0f);
    s.layers = 1u;
    s.collidesWith = ~0u; // back to the defaults: the plain group again
    w.setSurface(box, s);
    EXPECT_EQ(w.surface(box).collidesWith, ~0u);
}

// Kees 2026-11-30 (a heel through a stair's edge): a sole's hull cast down lands on the edge of the tread above even when its
// middle is over the tread below; three rays down its middle went past the edge. The cost is printed (the contact research
// measured 1.4 us a cast with 24 points).
TEST(RigidWorld, ASolesHullCastDownLandsOnAStairsEdge) {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    khy::RigidWorld w(s);
    auto block = [&](glm::vec3 min, glm::vec3 max) {
        khy::RigidWorld::BodyDesc d;
        d.motion = khy::RigidWorld::Motion::Static;
        d.halfExtents = (max - min) * 0.5f;
        d.position = (min + max) * 0.5f;
        w.add(d);
    };
    block({ -2, -1, -2 }, { 2, 0, 2 });       // the tread below, top at 0
    block({ -2, 0, -2 }, { 2, 0.2f, 0.0f }); // the step above: top 0.2, its edge at z = 0
    w.optimizeBroadPhase();
    // A 24 cm by 9 cm sole, its heel 4 cm over the step above, its ball out over the tread below, 3 cm up.
    std::vector<glm::vec3> sole;
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 4; ++j) sole.push_back({ -0.045f + 0.03f * static_cast<float>(j), 0.03f, -0.04f + 0.048f * static_cast<float>(i) });
    const float above = 0.25f;
    std::vector<glm::vec3> from = sole;
    for (glm::vec3& p : from) p.y += above;
    const auto h = w.castConvex(from, { 0, -above - 0.1f, 0 });
    ASSERT_TRUE(h.hit);
    const float drop = (above + 0.1f) * h.when;
    EXPECT_NEAR(from[0].y - drop, 0.2f, 0.002f); // on the edge's top, not through it to the tread below
    // A ray down the sole's middle (x 0, z 0.04: over the tread below) misses the edge.
    const auto r = w.raycast({ 0.0f, 0.5f, 0.04f }, { 0, -1, 0 }, 1.0f);
    ASSERT_TRUE(r.hit);
    EXPECT_NEAR(r.point.y, 0.0f, 0.002f);

    const int n = 2000;
    const auto t0 = std::chrono::steady_clock::now();
    float sum = 0.0f;
    for (int k = 0; k < n; ++k) sum += w.castConvex(from, { 0, -above - 0.1f, 0 }).when;
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / n;
    std::printf("sole hull cast (24 points, building the hull each time): %.2f us\n", us);
    EXPECT_GT(sum, 0.0f);
}

// A ball rolled over a flat floor slows down and stops, with every touch memory setting. Jolt remembers a pair's
// contact points while the two have moved little against each other; on a rolling ball the remembered point turns
// away with the ball and the floor no longer brakes it. Before balls were kept out of that memory (30 Nov 2026) this
// ball rolled on for ever: at 0.06 m/s with Jolt's own memory of 1 mm, at 0.12 m/s with two steps per frame, at 0.3 to
// 0.48 m/s with the 5 mm the physics theory demo uses, and a pile it lay under never went to sleep.
// A ball nobody set a spin loss on (every ball a game spawns) lies still within seconds; one set to keep rolling does.
TEST(RigidWorld, ABallLeftToItselfStopsRollingAndAMarbleKeepsRolling) {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    s.maxBodies = 256;
    khy::RigidWorld world(s);
    khy::RigidWorld::BodyDesc floor;
    floor.shape = khy::RigidWorld::Shape::Box;
    floor.halfExtents = {60.0f, 0.5f, 60.0f};
    floor.position = {0.0f, -0.5f, 0.0f};
    floor.motion = khy::RigidWorld::Motion::Static;
    world.add(floor);
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::Sphere;
    b.radius = 0.15f;
    b.position = {0.0f, 0.151f, 0.0f};
    b.velocity = {3.0f, 0.0f, 0.0f};
    const auto ball = world.add(b);
    b.position = {0.0f, 0.151f, 5.0f};
    b.spinLoss = 0.0f;
    const auto marble = world.add(b);
    for (int t = 0; t < 900; ++t) world.step(1.0f / 60.0f);
    EXPECT_LT(glm::length(world.velocity(ball)), 0.0005f) << "a ball still creeps after 15 s";
    EXPECT_LT(world.position(ball).x, 8.0f);
    EXPECT_GT(glm::length(world.velocity(marble)), 1.0f) << "a marble set to keep rolling stopped";
}

TEST(RigidWorld, ARollingBallSlowsDownAndStopsWhateverTheTouchMemory) {
    for (int variant = 0; variant < 4; ++variant) {
        khy::RigidWorld::Settings s;
        s.threads = 0;
        s.maxBodies = 256;
        if (variant & 1) s.stepsPerFrame = 2;
        if (variant & 2) {
            s.contactMemory = 0.005f;
            s.overlapAllowed = 0.001f;
        }
        khy::RigidWorld world(s);
        khy::RigidWorld::BodyDesc floor;
        floor.shape = khy::RigidWorld::Shape::Box;
        floor.halfExtents = {20.0f, 0.5f, 20.0f};
        floor.position = {0.0f, -0.5f, 0.0f};
        floor.motion = khy::RigidWorld::Motion::Static;
        world.add(floor);
        khy::RigidWorld::BodyDesc b;
        b.shape = khy::RigidWorld::Shape::Sphere;
        b.radius = 0.08f;
        b.spinLoss = 0.8f;
        b.position = {0.0f, 0.081f, 0.0f};
        b.velocity = {1.0f, 0.0f, 0.0f};
        const auto ball = world.add(b);
        ASSERT_NE(ball, khy::RigidWorld::kNoBody);
        for (int t = 0; t < 600; ++t) world.step(1.0f / 60.0f);
        EXPECT_LT(glm::length(world.velocity(ball)), 0.06f) << "after 10 s, steps per frame " << ((variant & 1) + 1) << ", loose memory " << ((variant >> 1) & 1);
        for (int t = 0; t < 900; ++t) world.step(1.0f / 60.0f);
        EXPECT_LT(glm::length(world.velocity(ball)), 0.005f) << "after 25 s, steps per frame " << ((variant & 1) + 1) << ", loose memory " << ((variant >> 1) & 1);
    }
}

// Balls removed many at once are forgotten like balls removed one by one (the list of rolling balls is walked before
// every step), and balls made afterwards still slow down and stop.
TEST(RigidWorld, BallsRemovedTogetherAreForgottenAndNewOnesStillStop) {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    s.maxBodies = 256;
    khy::RigidWorld world(s);
    khy::RigidWorld::BodyDesc floor;
    floor.shape = khy::RigidWorld::Shape::Box;
    floor.halfExtents = {20.0f, 0.5f, 20.0f};
    floor.position = {0.0f, -0.5f, 0.0f};
    floor.motion = khy::RigidWorld::Motion::Static;
    world.add(floor);
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::Sphere;
    b.radius = 0.08f;
    b.spinLoss = 0.8f;
    b.velocity = {1.0f, 0.0f, 0.0f};
    khy::RigidWorld::BodyId last = khy::RigidWorld::kNoBody;
    for (int round = 0; round < 3; ++round) {
        std::vector<khy::RigidWorld::BodyId> balls;
        for (int i = 0; i < 20; ++i) {
            b.position = {0.0f, 0.081f, float(i) * 0.5f - 5.0f};
            balls.push_back(world.add(b));
        }
        for (int t = 0; t < 30; ++t) world.step(1.0f / 60.0f);
        last = balls.back();
        balls.pop_back();
        world.remove(std::span<const khy::RigidWorld::BodyId>(balls));
        for (int t = 0; t < 30; ++t) world.step(1.0f / 60.0f);
        if (round < 2) world.remove(last);
    }
    EXPECT_EQ(world.bodyCount(), 2u); // the floor and the last ball
    for (int t = 0; t < 1500; ++t) world.step(1.0f / 60.0f);
    EXPECT_LT(glm::length(world.velocity(last)), 0.005f);
}

// Kees: "never pass tolerance". How deep bodies may rest in each other is a setting of the world that a game can change
// while it runs: a crate set 15 mm into the floor stays there with the engine's own 20 mm and is pushed out with 1 mm.
TEST(RigidWorld, TheAllowedOverlapCanBeTightenedWhileTheWorldRuns) {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    s.maxBodies = 256;
    khy::RigidWorld world(s);
    EXPECT_FLOAT_EQ(world.overlapAllowed(), 0.02f);
    khy::RigidWorld::BodyDesc floor;
    floor.shape = khy::RigidWorld::Shape::Box;
    floor.halfExtents = {10.0f, 0.5f, 10.0f};
    floor.position = {0.0f, -0.5f, 0.0f};
    floor.motion = khy::RigidWorld::Motion::Static;
    world.add(floor);
    khy::RigidWorld::BodyDesc crate;
    crate.shape = khy::RigidWorld::Shape::Box;
    crate.halfExtents = {0.2f, 0.2f, 0.2f};
    crate.position = {0.0f, 0.2f - 0.015f, 0.0f};
    const auto body = world.add(crate);
    for (int i = 0; i < 120; ++i) world.step(1.0f / 60.0f);
    const float sunk = 0.2f - world.position(body).y;
    EXPECT_GT(sunk, 0.010f) << "with 20 mm allowed it stays in the floor";
    world.setOverlapAllowed(0.001f);
    EXPECT_FLOAT_EQ(world.overlapAllowed(), 0.001f);
    world.addVelocity(body, glm::vec3(0.0f, 0.01f, 0.0f)); // wakes it
    for (int i = 0; i < 120; ++i) world.step(1.0f / 60.0f);
    EXPECT_LT(0.2f - world.position(body).y, 0.003f) << "with 1 mm allowed it is pushed out";
    world.setOverlapAllowed(9.0f);
    EXPECT_FLOAT_EQ(world.overlapAllowed(), 0.05f) << "never more than 5 cm";
    // A world made with the setting uses it from the start, also when it is not the engine's own.
    khy::RigidWorld::Settings tight = s;
    tight.overlapAllowed = 0.001f;
    khy::RigidWorld second(tight);
    EXPECT_FLOAT_EQ(second.overlapAllowed(), 0.001f);
}

// Kees 19 Dec: furniture placed snugly in a KD house "starts exploding out of the house". Jolt pushes bodies that sit in
// each other apart by moving them (no speed), each touch point up to 4 cm a push round; with KD's 6 push rounds a crate
// set 12 cm into a wall came out in one step [theory], through a thin wall if that is what lay past it. With
// Settings::pushOutSpeed it slides out over a few frames, ends out of the wall without being thrown, and the pair is
// kept once for the Problems line (takeDeepOverlaps).
TEST(RigidWorld, AThingSetIntoAWallSlidesOutGentlyAndIsNamedOnce) {
    struct Run {
        float biggestStep = 0.0f, endGap = 0.0f, endSpeed = 0.0f;
        size_t reported = 0;
        float depth = 0.0f;
    };
    auto run = [](float pushOut) {
        khy::RigidWorld::Settings s;
        s.threads = 0;
        s.maxBodies = 64;
        s.gravity = glm::vec3(0.0f);
        s.solverPushRounds = 6; // KD's
        s.overlapAllowed = 0.01f;
        s.pushOutSpeed = pushOut;
        khy::RigidWorld w(s);
        khy::RigidWorld::BodyDesc wall;
        wall.shape = khy::RigidWorld::Shape::Box;
        wall.halfExtents = {1.0f, 1.0f, 0.05f}; // 10 cm of drywall
        wall.motion = khy::RigidWorld::Motion::Static;
        w.add(wall);
        khy::RigidWorld::BodyDesc crate;
        crate.shape = khy::RigidWorld::Shape::Box;
        crate.halfExtents = glm::vec3(0.2f);
        crate.position = {0.0f, 0.0f, 0.05f + 0.2f - 0.12f}; // 12 cm into the wall's front
        crate.density = 300.0f;
        const auto box = w.add(crate);
        Run r;
        float last = crate.position.z;
        for (int i = 0; i < 120; ++i) {
            w.step(1.0f / 60.0f);
            const float z = w.position(box).z;
            r.biggestStep = std::max(r.biggestStep, std::fabs(z - last));
            last = z;
            for (const khy::RigidWorld::DeepOverlap& o : w.takeDeepOverlaps()) {
                ++r.reported;
                r.depth = o.depth;
            }
        }
        r.endGap = last - 0.25f;
        r.endSpeed = glm::length(w.velocity(box));
        return r;
    };
    const Run capped = run(3.0f);
    EXPECT_LE(capped.biggestStep, 3.0f / 60.0f * 1.5f) << "about 5 cm a frame at most";
    EXPECT_GT(capped.endGap, -0.015f) << "and out of the wall in the end (within the allowed overlap)";
    EXPECT_LT(capped.endSpeed, 0.1f) << "slid out, not thrown";
    EXPECT_EQ(capped.reported, 1u) << "the pair once";
    EXPECT_NEAR(capped.depth, 0.12f, 0.02f);
    const Run before = run(0.0f);
    EXPECT_GT(before.biggestStep, capped.biggestStep) << "no cap: it jumps out faster";
    EXPECT_EQ(before.reported, 1u) << "the report is there either way";
}

// CB 2026-12-01 on Kees's PC: a player standing in a slept rubble heap kept 150 pieces awake for as long as he stood
// there: Jolt's character leans its weight on the body under its feet and nudges every body it touches, each step,
// and that wakes a sleeper. A character that stands still now leaves sleepers asleep; walking wakes them as before.
TEST(RigidWorld, ACharacterStandingStillLeavesSleepingBodiesAsleep) {
    auto run = [](bool wakes, int& awake, bool& slabAsleep, bool& barrelAsleep, bool& wokeByWalking) {
        khy::RigidWorld::Settings s;
        s.threads = 0;
        s.standingCharactersWakeSleepers = wakes;
        khy::RigidWorld w(s);
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(20.0f, 0.5f, 20.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w.add(g);
        khy::RigidWorld::BodyDesc slab; // a loose slab to stand on
        slab.shape = khy::RigidWorld::Shape::Box;
        slab.motion = khy::RigidWorld::Motion::Dynamic;
        slab.halfExtents = glm::vec3(0.8f, 0.1f, 0.8f);
        slab.mass = 100.0f;
        slab.position = glm::vec3(0.0f, 0.1f, 0.0f);
        const auto slabId = w.add(slab);
        khy::RigidWorld::BodyDesc barrel; // a barrel lying on the slab, against where he will stand
        barrel.shape = khy::RigidWorld::Shape::Box;
        barrel.motion = khy::RigidWorld::Motion::Dynamic;
        barrel.halfExtents = glm::vec3(0.2f, 0.3f, 0.2f);
        barrel.mass = 27.0f;
        barrel.position = glm::vec3(0.45f, 0.5f, 0.0f); // 5 cm inside his 0.3 m capsule: he leans on it
        const auto barrelId = w.add(barrel);
        khy::RigidWorld::BodyDesc post = g; // a fixed post behind the barrel: it is wedged between him and the post
        post.halfExtents = glm::vec3(0.1f, 0.5f, 0.5f);
        post.position = glm::vec3(0.45f + 0.2f + 0.1f, 0.7f, 0.0f);
        w.add(post);
        khy::RigidWorld::CharacterDesc cd;
        cd.radius = 0.3f;
        cd.height = 1.8f;
        cd.position = glm::vec3(0.0f, 0.2f, 0.0f);
        const auto ch = w.addCharacter(cd);
        int awakeSteps = 0; // of the last 8 of 10 s he stands
        for (int i = 0; i < 600; ++i) {
            w.step(1.0f / 60.0f);
            if (i >= 120 && (w.isActive(slabId) || w.isActive(barrelId))) ++awakeSteps;
        }
        awake = awakeSteps;
        slabAsleep = !w.isActive(slabId);
        barrelAsleep = !w.isActive(barrelId);
        khy::RigidWorld::CharacterInput in;
        in.move = glm::vec3(1.4f, 0.0f, 0.0f); // he walks into the barrel
        w.setCharacterInput(ch, in);
        wokeByWalking = false;
        for (int i = 0; i < 60 && !wokeByWalking; ++i) {
            w.step(1.0f / 60.0f);
            wokeByWalking = w.isActive(barrelId);
        }
    };
    bool slabOld = false, barrelOld = false, walkOld = false, slabNow = false, barrelNow = false, walkNow = false;
    int awakeOld = 0, awakeNow = 0;
    run(true, awakeOld, slabOld, barrelOld, walkOld);
    run(false, awakeNow, slabNow, barrelNow, walkNow);
    std::printf("[standing character] steps (of 480) in which the slab or the barrel was awake while he stood: %d as before, %d now; walking into the barrel wakes it: %d\n", awakeOld,
                awakeNow, int(walkNow));
    EXPECT_GT(awakeOld, 240) << "the fault this fixes does not show the old way: the test proves nothing";
    EXPECT_EQ(awakeNow, 0);
    EXPECT_TRUE(slabNow);
    EXPECT_TRUE(barrelNow);
    EXPECT_TRUE(walkNow);
}

// PC 2026-12-01: a player standing ON a loose barrel kept it awake for 14 s (and the heap round it): his weight is
// added to it every step. Once the body under a standing character has hardly moved for a second, the weight leaves
// it alone, and it sleeps.
TEST(RigidWorld, ALooseBodyUnderAStandingCharacterComesToRest) {
    auto awakeSteps = [](bool wakes) {
        khy::RigidWorld::Settings s;
        s.threads = 0;
        s.standingCharactersWakeSleepers = wakes;
        khy::RigidWorld w(s);
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(20.0f, 0.5f, 20.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w.add(g);
        khy::RigidWorld::BodyDesc crate; // light, and on a slight slope of rubble it would creep under him
        crate.shape = khy::RigidWorld::Shape::Box;
        crate.motion = khy::RigidWorld::Motion::Dynamic;
        crate.halfExtents = glm::vec3(0.5f, 0.25f, 0.5f);
        crate.mass = 27.0f;
        crate.position = glm::vec3(0.0f, 0.25f, 0.0f);
        const auto crateId = w.add(crate);
        khy::RigidWorld::CharacterDesc cd;
        cd.radius = 0.3f;
        cd.height = 1.8f;
        cd.position = glm::vec3(0.1f, 0.5f, 0.0f);
        w.addCharacter(cd);
        int awake = 0;
        for (int i = 0; i < 600; ++i) {
            w.step(1.0f / 60.0f);
            if (i >= 240 && w.isActive(crateId)) ++awake; // from 4 s on
        }
        return awake;
    };
    const int before = awakeSteps(true), now = awakeSteps(false);
    std::printf("[standing on a loose crate] steps (of 360, from 4 s on) in which it was awake: %d as before, %d now\n", before, now);
    EXPECT_GT(before, 180) << "the fault this fixes does not show the old way: the test proves nothing";
    EXPECT_EQ(now, 0);
}

// Kontact section 59: very fast thin things need 4 collision steps; a game sets it (game.json or physics.setStepsPerFrame).
TEST(RigidWorld, StepsPerFrameCanBeSetWhileItRuns) {
    khy::RigidWorld w(single());
    EXPECT_EQ(w.stepsPerFrame(), 1);
    w.setStepsPerFrame(4);
    EXPECT_EQ(w.stepsPerFrame(), 4);
    w.setStepsPerFrame(99);
    EXPECT_EQ(w.stepsPerFrame(), 8);
    w.step(1.0f / 60.0f);
}

// G470: with crumbsTouchCrumbs off, rubble falls through rubble (no pair between them) but still lands on the floor and on
// solid bodies; switched on again, a crumb dropped on a crumb rests on it as before.
TEST(RigidWorld, CrumbsPassThroughCrumbsWhenTheGameSaysSo) {
    for (const bool touch : { true, false }) {
        khy::RigidWorld::Settings s = single();
        s.crumbsTouchCrumbs = touch;
        khy::RigidWorld w(s);
        ground(w);
        EXPECT_EQ(w.crumbsTouchCrumbs(), touch);
        khy::RigidWorld::BodyDesc d;
        d.halfExtents = glm::vec3(0.1f);
        d.debris = true;
        d.position = glm::vec3(0.0f, 0.1f, 0.0f);
        const auto low = w.add(d);
        d.position = glm::vec3(0.0f, 0.6f, 0.0f);
        const auto high = w.add(d); // a crumb over a crumb
        d.debris = false;
        d.position = glm::vec3(2.0f, 0.1f, 0.0f);
        const auto solid = w.add(d);
        d.debris = true;
        d.position = glm::vec3(2.0f, 0.6f, 0.0f);
        const auto onSolid = w.add(d); // a crumb over a solid piece
        size_t pairs = 0;
        for (int i = 0; i < 120; ++i) {
            w.step(1.0f / 60.0f);
            pairs = std::max(pairs, w.lastStepParts().touchingPairs);
        }
        EXPECT_NEAR(w.position(low).y, 0.1f, 0.02f);
        EXPECT_NEAR(w.position(high).y, touch ? 0.3f : 0.1f, 0.03f) << (touch ? "rests on the crumb" : "falls through to the floor");
        EXPECT_NEAR(w.position(solid).y, 0.1f, 0.02f);
        EXPECT_NEAR(w.position(onSolid).y, 0.3f, 0.03f) << "a crumb still lands on a solid piece";
        EXPECT_GE(pairs, touch ? 4u : 3u) << "each body on the floor, the crumb on the solid one, and on: the crumbs";
    }
    // Switched while the world runs, from the next step.
    khy::RigidWorld w(single());
    ground(w);
    w.setCrumbsTouchCrumbs(false);
    EXPECT_FALSE(w.crumbsTouchCrumbs());
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.1f);
    d.debris = true;
    d.position = glm::vec3(0.0f, 0.1f, 0.0f);
    w.add(d);
    d.position = glm::vec3(0.0f, 0.6f, 0.0f);
    const auto high = w.add(d);
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(high).y, 0.1f, 0.03f);
    w.setCrumbsTouchCrumbs(true);
    d.position = glm::vec3(0.0f, 0.6f, 0.0f);
    const auto third = w.add(d);
    for (int i = 0; i < 120; ++i) w.step(1.0f / 60.0f);
    EXPECT_GT(w.position(third).y, 0.25f) << "on again: it rests on the crumbs below";
}

// G984 round 3: KD had 520 of 1015 bodies awake for minutes. Jolt puts a body that stays in place to sleep by itself
// (a heap too), so they were woken again and again: setSurface woke a body on every call, and the prefab copies' layers
// are put back on each update when they read back otherwise. The same surface again is no change and wakes nothing.
TEST(RigidWorld, SettingTheSameSurfaceAgainWakesNothing) {
    using W = khy::RigidWorld;
    W w(single());
    ground(w);
    W::BodyDesc d;
    d.halfExtents = glm::vec3(0.25f);
    d.position = glm::vec3(0.0f, 0.3f, 0.0f);
    d.layers = 2u;
    d.collidesWith = 3u;
    const W::BodyId crate = w.add(d);
    W::BodyDesc on = d; // one resting on it, woken with it
    on.position = glm::vec3(0.0f, 0.8f, 0.0f);
    const W::BodyId top = w.add(on);
    for (int i = 0; i < 240; ++i) w.step(1.0f / 60.0f);
    ASSERT_FALSE(w.isActive(crate)) << "settled";
    // A heap of 120 in a pit still falls asleep by itself: Jolt's sleep is not the problem.
    for (int k = 0; k < 4; ++k) {
        W::BodyDesc wall;
        wall.motion = W::Motion::Static;
        wall.halfExtents = k < 2 ? glm::vec3(0.1f, 1.0f, 0.8f) : glm::vec3(0.8f, 1.0f, 0.1f);
        const glm::vec3 at[] = { { -0.7f, 1, 0 }, { 0.7f, 1, 0 }, { 0, 1, -0.7f }, { 0, 1, 0.7f } };
        wall.position = at[k] + glm::vec3(10.0f, 0.0f, 0.0f);
        w.add(wall);
    }
    std::vector<W::BodyId> heap;
    for (int i = 0; i < 120; ++i) {
        W::BodyDesc p;
        p.halfExtents = glm::vec3(0.04f + 0.03f * float(i % 3), 0.03f + 0.02f * float(i % 4), 0.05f + 0.02f * float(i % 5));
        p.position = glm::vec3(9.55f + 0.15f * float(i % 7), 0.2f + 0.12f * float(i / 49), -0.45f + 0.15f * float((i / 7) % 7));
        p.rotation = glm::angleAxis(0.3f * float(i), glm::normalize(glm::vec3(1, 2, 3)));
        heap.push_back(w.add(p));
    }
    for (int i = 0; i < 60 * 8; ++i) {
        w.setSurface(crate, w.surface(crate)); // what a caller that sets it each update does
        w.step(1.0f / 60.0f);
    }
    EXPECT_FALSE(w.isActive(crate)) << "the same surface each frame: still asleep";
    EXPECT_FALSE(w.isActive(top));
    size_t heapAwake = 0;
    for (W::BodyId b : heap) heapAwake += w.isActive(b) ? 1 : 0;
    EXPECT_EQ(heapAwake, 0u);
    W::Surface slick = w.surface(crate);
    EXPECT_EQ(slick.layers, 2u);
    EXPECT_EQ(slick.collidesWith, 3u);
    slick.friction = 0.05f;
    w.setSurface(crate, slick);
    EXPECT_TRUE(w.isActive(crate)) << "a new surface is felt at once";
    EXPECT_FLOAT_EQ(w.surface(crate).friction, 0.05f);
}

// Code review R16: a heap with more touches than a step had room for lost some without a word, and its bodies went through
// the floor (of 20,000 packed boxes about 1,000 in 20 steps). Here a quarter as many boxes in a world for a quarter as many.
TEST(RigidWorld, ABigPackedHeapLosesNoTouchesAndNothingGoesThroughTheFloor) {
    khy::RigidWorld::Settings s = single();
    s.threads = -1;
    s.maxBodies = 16384;
    khy::RigidWorld w(s);
    ground(w);
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.1f);
    std::vector<khy::RigidWorld::BodyId> boxes;
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 25; ++x)
            for (int z = 0; z < 25; ++z) {
                d.position = glm::vec3(0.2f * float(x) - 2.5f, 0.1f + 0.2f * float(y), 0.2f * float(z) - 2.5f);
                boxes.push_back(w.add(d));
            }
    for (int i = 0; i < 20; ++i) w.step(1.0f / 60.0f);
    int sunk = 0;
    for (const auto b : boxes) sunk += w.position(b).y < 0.05f ? 1 : 0;
    EXPECT_EQ(sunk, 0);
}

// Code review R17: the step's scratch memory was 16 MB whatever maxBodies was; the contacts' share of it grows with maxBodies
// and the program stopped at the first step.
TEST(RigidWorld, AWorldForVeryManyBodiesHasTheMemoryForItsStep) {
    khy::RigidWorld::Settings s = single();
    s.maxBodies = 200000;
    khy::RigidWorld w(s);
    ground(w);
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.5f);
    d.position = glm::vec3(0.0f, 0.6f, 0.0f);
    const auto box = w.add(d);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(box).y, 0.5f, 0.05f);
}

// Code review R15: a body deleted in the editor leaves the world but is kept for the undo. Its joints and its car went on
// without it, and the next step stopped the program. They wait now, and go on when it is back.
TEST(RigidWorld, ABodyTakenOutTakesItsJointWithItAndTheJointHoldsAgainWhenItIsBack) {
    khy::RigidWorld w(single());
    ground(w);
    khy::RigidWorld::BodyDesc d;
    d.halfExtents = glm::vec3(0.2f);
    d.motion = khy::RigidWorld::Motion::Static;
    d.position = glm::vec3(0.0f, 5.0f, 0.0f);
    const auto hook = w.add(d);
    d.motion = khy::RigidWorld::Motion::Dynamic;
    d.position = glm::vec3(0.0f, 4.0f, 0.0f);
    const auto upper = w.add(d);
    d.position = glm::vec3(0.0f, 3.0f, 0.0f);
    const auto lower = w.add(d);
    khy::RigidWorld::JointDesc j;
    j.type = khy::RigidWorld::JointType::Ball;
    j.a = hook;
    j.b = upper;
    j.anchor = glm::vec3(0.0f, 4.5f, 0.0f);
    ASSERT_NE(w.addJoint(j), 0u);
    j.a = upper;
    j.b = lower;
    j.anchor = glm::vec3(0.0f, 3.5f, 0.0f);
    ASSERT_NE(w.addJoint(j), 0u);
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(lower).y, 3.0f, 0.05f) << "the two hang under the hook";

    ASSERT_TRUE(w.setInWorld(lower, false));
    // Nothing a script still asks of it wakes a body that isn't there.
    w.setVelocity(lower, glm::vec3(1.0f));
    w.setAngularVelocity(lower, glm::vec3(1.0f));
    w.addVelocity(lower, glm::vec3(1.0f));
    w.addImpulse(lower, glm::vec3(1.0f), glm::vec3(0.0f, 3.0f, 0.0f));
    w.setTransform(lower, glm::vec3(0.0f, 9.0f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    w.moveKinematic(lower, glm::vec3(0.0f, 9.0f, 0.0f), glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f / 60.0f);
    w.addVelocity(upper, glm::vec3(0.5f, 0.0f, 0.0f)); // awake: the joint between them is worked on
    for (int i = 0; i < 60; ++i) w.step(1.0f / 60.0f);
    EXPECT_NEAR(w.position(upper).y, 4.0f, 0.2f) << "the other one still hangs";

    ASSERT_TRUE(w.setInWorld(lower, true));
    w.addVelocity(lower, glm::vec3(0.0f, 0.1f, 0.0f));
    for (int i = 0; i < 240; ++i) w.step(1.0f / 60.0f);
    EXPECT_GT(w.position(lower).y, 2.8f) << "back, its joint holds it again";

    // Removed for good while it is out: its joint goes too, one by one and many at once.
    ASSERT_TRUE(w.setInWorld(lower, false));
    w.remove(lower);
    ASSERT_TRUE(w.setInWorld(upper, false));
    const std::vector<khy::RigidWorld::BodyId> gone{ upper };
    w.remove(gone);
    w.addVelocity(hook, glm::vec3(0.0f));
    for (int i = 0; i < 10; ++i) w.step(1.0f / 60.0f);
    EXPECT_EQ(w.bodyCount(), 2u);
}
