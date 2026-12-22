// khy::DistanceMap and RigidWorld::Shape::DistanceMap (research/contact-theory.md): moving bodies that touch on their
// real faces. The tests are the claims: a ring keeps its hole (a ball falls through it; with a hull it lands on an
// invisible lid), rings come to rest on each other without sinking in, a ray goes through the hole, and a model's
// map knows inside from outside.
#include "khy/Parse.h"
#include "khy/Cloth.h"
#include "khy/DistanceMap.h"
#include "khy/RigidWorld.h"
#include "khy/Text.h"
#include "khy/Index.h"

#include <gtest/gtest.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace {

struct TriMesh {
    std::vector<glm::vec3> points;
    std::vector<uint32_t> indices;
};

// KHY_TEST_ULP_SEED=<n>: every generated corner moves by about one float step (what another libm's sin and cos do), to find out
// whether a test result stands on one platform's rounding (G524, Windows: MinGW's libm differs from glibc's in the last bit).
void jitterUlps(std::vector<glm::vec3>& points, unsigned salt) {
    const char* seed = std::getenv("KHY_TEST_ULP_SEED");
    if (!seed || !*seed) return;
    uint32_t state = uint32_t(khy::toInt(seed)) * 2654435761u + salt * 40503u + 12345u;
    auto next = [&state] { state = state * 1664525u + 1013904223u; return float((state >> 8) & 0xffff) / 32768.0f - 1.0f; };
    for (glm::vec3& p : points)
        for (int k = 0; k < 3; ++k) p[k] += p[k] * 1.19e-7f * next();
}

// A ring lying flat (round the y axis): R to the middle of its tube, r the tube's radius.
TriMesh ring(float R, float r, int around = 16, int tube = 12) {
    TriMesh m;
    for (int i = 0; i < around; ++i)
        for (int j = 0; j < tube; ++j) {
            const float a = 6.2831853f * float(i) / float(around), b = 6.2831853f * float(j) / float(tube);
            m.points.push_back({(R + r * std::cos(b)) * std::cos(a), r * std::sin(b), (R + r * std::cos(b)) * std::sin(a)});
        }
    for (int i = 0; i < around; ++i)
        for (int j = 0; j < tube; ++j) {
            const uint32_t p00 = uint32_t(i * tube + j), p10 = uint32_t(((i + 1) % around) * tube + j);
            const uint32_t p01 = uint32_t(i * tube + (j + 1) % tube), p11 = uint32_t(((i + 1) % around) * tube + (j + 1) % tube);
            for (uint32_t x : {p00, p01, p10, p10, p01, p11}) m.indices.push_back(x);
        }
    jitterUlps(m.points, 1);
    return m;
}

// A ball of 162 corners and 320 faces (an icosahedron split twice).
TriMesh ball(float radius) {
    TriMesh m;
    const float t = (1.0f + std::sqrt(5.0f)) / 2.0f;
    m.points = {{-1, t, 0}, {1, t, 0}, {-1, -t, 0}, {1, -t, 0}, {0, -1, t}, {0, 1, t}, {0, -1, -t}, {0, 1, -t}, {t, 0, -1}, {t, 0, 1}, {-t, 0, -1}, {-t, 0, 1}};
    m.indices = {0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8,
                 3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1};
    for (int level = 0; level < 2; ++level) {
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> mids;
        auto mid = [&](uint32_t a, uint32_t b) {
            const auto key = std::minmax(a, b);
            if (auto it = mids.find(key); it != mids.end()) return it->second;
            m.points.push_back((m.points[a] + m.points[b]) * 0.5f);
            return mids[key] = uint32_t(m.points.size() - 1);
        };
        std::vector<uint32_t> next;
        for (size_t i = 0; i < m.indices.size(); i += 3) {
            const uint32_t a = m.indices[i], b = m.indices[i + 1], c = m.indices[i + 2], ab = mid(a, b), bc = mid(b, c), ca = mid(c, a);
            for (uint32_t x : {a, ab, ca, b, bc, ab, c, ca, bc, ab, bc, ca}) next.push_back(x);
        }
        m.indices = next;
    }
    for (glm::vec3& p : m.points) p = glm::normalize(p) * radius;
    return m;
}

khy::RigidWorld::Settings quiet() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    s.maxBodies = 256;
    return s;
}
void floorOf(khy::RigidWorld& world) {
    khy::RigidWorld::BodyDesc f;
    f.shape = khy::RigidWorld::Shape::Box;
    f.halfExtents = {10.0f, 0.5f, 10.0f};
    f.position = {0.0f, -0.5f, 0.0f};
    f.motion = khy::RigidWorld::Motion::Static;
    world.add(f);
}
khy::RigidWorld::BodyDesc bodyOf(const TriMesh& m, khy::RigidWorld::Shape shape, const glm::vec3& at) {
    khy::RigidWorld::BodyDesc d;
    d.shape = shape;
    d.points = m.points;
    d.indices = m.indices;
    d.position = at;
    d.density = 600.0f;
    return d;
}

} // namespace

TEST(DistanceMap, KnowsInsideFromOutsideAndHowFar) {
    const TriMesh b = ball(0.5f);
    EXPECT_TRUE(khy::DistanceMap::closed(b.indices));
    const khy::DistanceMap map = khy::DistanceMap::bake(b.points, b.indices, 32, 0.05f);
    ASSERT_FALSE(map.empty());
    float d = 0.0f;
    ASSERT_TRUE(map.sample({0.0f, 0.0f, 0.0f}, d));
    EXPECT_NEAR(d, -0.5f, 0.05f); // the faces lie a little inside the true ball, and the middle is a peak the cells round off
    ASSERT_TRUE(map.sample({0.52f, 0.0f, 0.0f}, d));
    EXPECT_NEAR(d, 0.02f, 0.015f);
    ASSERT_TRUE(map.sample({0.3f, 0.0f, 0.0f}, d));
    EXPECT_NEAR(d, -0.2f, 0.02f);
    EXPECT_FALSE(map.sample({2.0f, 0.0f, 0.0f}, d));
    const glm::vec3 out = map.wayOut({0.0f, 0.4f, 0.0f});
    EXPECT_GT(out.y, 0.95f);
}

TEST(DistanceMap, ClothReadsItsWayOutFromOneReadUnlessTurnedOff) {
    // G442: on by default (KHY_KONTACT_CLOTH_NORMAL not set), "old" is the switch back to wayOut()'s six samples.
    EXPECT_TRUE(khy::clothWayOutFromOneRead(nullptr));
    EXPECT_TRUE(khy::clothWayOutFromOneRead(""));
    EXPECT_TRUE(khy::clothWayOutFromOneRead("new"));
    EXPECT_TRUE(khy::clothWayOutFromOneRead("olden"));
    EXPECT_FALSE(khy::clothWayOutFromOneRead("old"));
}

// G442: the cloth path reads the distance and the way out from one cell. Same distance as sample(); the way out
// points like wayOut() (within a few degrees on a ball) and away from the middle, also right at the box's edge
// where wayOut()'s half-cell steps fall outside the box.
TEST(DistanceMap, OneReadGivesTheDistanceAndTheWayOut) {
    const TriMesh b = ball(0.5f);
    const khy::DistanceMap map = khy::DistanceMap::bake(b.points, b.indices, 32, 0.05f);
    ASSERT_FALSE(map.empty());
    uint32_t seed = 7;
    const auto next = [&] { seed = seed * 1664525u + 1013904223u; return float(seed >> 8) / float(1u << 24); };
    int checked = 0;
    float worstCos = 1.0f;
    for (int i = 0; i < 2000; ++i) {
        const glm::vec3 p = map.boxMin() + (map.boxMax() - map.boxMin()) * glm::vec3(next(), next(), next());
        float d1 = 0.0f, d2 = 0.0f;
        glm::vec3 out;
        ASSERT_EQ(map.sample(p, d1), map.sample(p, d2, out));
        if (!map.sample(p, d1)) continue;
        EXPECT_FLOAT_EQ(d1, d2);
        EXPECT_NEAR(glm::length(out), 1.0f, 1e-4f);
        const float r = glm::length(p);
        if (r < 0.15f) continue; // the middle is a peak: no one way out
        EXPECT_GT(glm::dot(out, p / r), 0.8f) << "at " << p.x << " " << p.y << " " << p.z;
        if (r > 0.3f && r < 0.53f) worstCos = std::min(worstCos, glm::dot(out, map.wayOut(p)));
        ++checked;
    }
    EXPECT_GT(checked, 1000);
    EXPECT_GT(worstCos, 0.97f); // within ~14 degrees of wayOut() near the faces
    float d = 0.0f;
    glm::vec3 out;
    EXPECT_FALSE(map.sample({2.0f, 0.0f, 0.0f}, d, out));
    ASSERT_TRUE(map.sample({0.0f, map.boxMax().y - 1e-3f, 0.0f}, d, out)); // the top edge of the box
    EXPECT_GT(out.y, 0.95f);
}

TEST(DistanceMap, ARingKeepsItsHole) {
    const TriMesh r = ring(0.3f, 0.06f);
    EXPECT_TRUE(khy::DistanceMap::closed(r.indices));
    EXPECT_NEAR(khy::DistanceMap::volume(r.points, r.indices), 2.0f * 9.8696f * 0.3f * 0.06f * 0.06f, 0.003f);
    const khy::DistanceMap map = khy::DistanceMap::bake(r.points, r.indices, 32, 0.03f);
    float d = 0.0f;
    ASSERT_TRUE(map.sample({0.0f, 0.0f, 0.0f}, d));
    EXPECT_NEAR(d, 0.24f, 0.03f); // the middle of the hole is outside, 24 cm from the tube (a peak, rounded off by a cell)
    ASSERT_TRUE(map.sample({0.3f, 0.0f, 0.0f}, d));
    EXPECT_LT(d, -0.03f); // the middle of the tube is inside
    ASSERT_TRUE(map.sample({0.33f, 0.0f, 0.0f}, d));
    EXPECT_NEAR(d, -0.03f, 0.012f); // halfway to its skin
}

TEST(DistanceMap, AnOpenMeshIsNotClosedAndFlatFacesGetPoints) {
    TriMesh open = ball(0.5f);
    open.indices.resize(open.indices.size() - 3);
    EXPECT_FALSE(khy::DistanceMap::closed(open.indices));
    const std::vector<glm::vec3> corners = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    const std::vector<uint32_t> one = {0, 1, 2};
    EXPECT_EQ(khy::DistanceMap::shellPoints(corners, one, 0.0f).size(), 3u);
    EXPECT_GT(khy::DistanceMap::shellPoints(corners, one, 0.1f).size(), 40u);
}

// The claim itself: a ball dropped over a lying ring falls through the hole when both touch on their faces, and
// lands on the lid a hull puts over the hole.
TEST(DistanceMapBodies, ABallFallsThroughARingAndAHullStopsIt) {
    const TriMesh r = ring(0.3f, 0.06f), b = ball(0.12f);
    auto run = [&](khy::RigidWorld::Shape shape) {
        khy::RigidWorld world(quiet());
        floorOf(world);
        khy::RigidWorld::BodyDesc held = bodyOf(r, shape, {0.0f, 1.0f, 0.0f});
        held.mass = 1.0e6f; // so heavy the ball cannot move it; gravity is taken away below
        const auto ringBody = world.add(held);
        EXPECT_NE(ringBody, khy::RigidWorld::kNoBody);
        const auto ballBody = world.add(bodyOf(b, shape, {0.0f, 1.5f, 0.0f}));
        EXPECT_NE(ballBody, khy::RigidWorld::kNoBody);
        for (int i = 0; i < 120; ++i) {
            world.setVelocity(ringBody, glm::vec3(0.0f)); // held in the air
            world.setAngularVelocity(ringBody, glm::vec3(0.0f));
            world.setTransform(ringBody, {0.0f, 1.0f, 0.0f}, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
            world.step(1.0f / 60.0f);
        }
        return world.position(ballBody).y;
    };
    EXPECT_LT(run(khy::RigidWorld::Shape::DistanceMap), 0.3f) << "the ball should lie on the floor under the ring";
    EXPECT_GT(run(khy::RigidWorld::Shape::ConvexHull), 0.9f) << "the ball should lie on the hull's lid";
}

// A true ball (Shape::Sphere) wider than the ring's hole comes to rest on the rim, not centimetres into it: its middle
// is then outside the ring's map, which is read at the nearest spot inside.
TEST(DistanceMapBodies, ABigBallRestsOnTheRimOfARing) {
    const TriMesh r = ring(0.3f, 0.06f);
    khy::RigidWorld::Settings s = quiet();
    s.overlapAllowed = 0.001f;
    khy::RigidWorld world(s);
    floorOf(world);
    khy::RigidWorld::BodyDesc held = bodyOf(r, khy::RigidWorld::Shape::DistanceMap, {0.0f, 1.0f, 0.0f});
    held.mass = 1.0e6f;
    held.mapPointSpacing = 0.02f;
    const auto ringBody = world.add(held);
    khy::RigidWorld::BodyDesc b;
    b.shape = khy::RigidWorld::Shape::Sphere;
    b.radius = 0.3f;
    b.position = {0.0f, 1.6f, 0.0f};
    const auto ballBody = world.add(b);
    for (int i = 0; i < 180; ++i) {
        world.setVelocity(ringBody, glm::vec3(0.0f));
        world.setAngularVelocity(ringBody, glm::vec3(0.0f));
        world.setTransform(ringBody, {0.0f, 1.0f, 0.0f}, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        world.step(1.0f / 60.0f);
    }
    // The ball touches the tube's circle (0.3 m out) from 0.36 m away: its middle is 0.199 m above the ring's.
    EXPECT_NEAR(world.position(ballBody).y, 1.199f, 0.012f);
}

// "Physics on" with nothing to choose: a ring gets its real faces, a ball of faces (no dents) and an open mesh get the wrap.
TEST(DistanceMapBodies, AutomaticPicksByTheModel) {
    khy::RigidWorld world(quiet());
    const TriMesh r = ring(0.3f, 0.06f), b = ball(0.12f);
    EXPECT_EQ(khy::automaticShape(r.points, r.indices), khy::RigidWorld::Shape::DistanceMap);
    EXPECT_EQ(khy::automaticShape(b.points, b.indices), khy::RigidWorld::Shape::ConvexHull);
    TriMesh open = r;
    open.indices.resize(open.indices.size() - 3);
    EXPECT_EQ(khy::automaticShape(open.points, open.indices), khy::RigidWorld::Shape::ConvexHull);
    // And a body made that way lets a ball through its hole.
    floorOf(world);
    khy::RigidWorld::BodyDesc held = bodyOf(r, khy::RigidWorld::Shape::Automatic, {0.0f, 1.0f, 0.0f});
    held.mass = 1.0e6f;
    const auto ringBody = world.add(held);
    const auto ballBody = world.add(bodyOf(b, khy::RigidWorld::Shape::Automatic, {0.0f, 1.5f, 0.0f}));
    ASSERT_NE(ringBody, khy::RigidWorld::kNoBody);
    ASSERT_NE(ballBody, khy::RigidWorld::kNoBody);
    for (int i = 0; i < 120; ++i) {
        world.setVelocity(ringBody, glm::vec3(0.0f));
        world.setAngularVelocity(ringBody, glm::vec3(0.0f));
        world.setTransform(ringBody, {0.0f, 1.0f, 0.0f}, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        world.step(1.0f / 60.0f);
    }
    EXPECT_LT(world.position(ballBody).y, 0.3f);
}

// Rings dropped on each other come to rest and do not end inside each other.
TEST(DistanceMapBodies, RingsComeToRestOnEachOtherWithoutSinkingIn) {
    const TriMesh r = ring(0.18f, 0.06f);
    khy::RigidWorld::Settings s = quiet();
    s.maxBodies = 65536; // Jolt keeps room for a quarter as many contacts: 256 bodies silently dropped touches here
    s.stepsPerFrame = 2;
    s.contactMemory = 0.005f;
    s.overlapAllowed = 0.001f;
    khy::RigidWorld world(s);
    floorOf(world);
    std::vector<khy::RigidWorld::BodyId> bodies;
    for (int i = 0; i < 6; ++i) {
        khy::RigidWorld::BodyDesc d = bodyOf(r, khy::RigidWorld::Shape::DistanceMap, {0.05f * float(i % 2), 0.3f + 0.55f * float(i), 0.03f * float(i % 3)});
        d.shareKey = "ring";
        d.mapPointSpacing = 0.02f; // this ring's corners are 7 cm apart: without points between them a tube sinks in between two
        d.rotation = glm::angleAxis(0.4f * float(i), glm::normalize(glm::vec3(1.0f, 0.3f, 0.2f)));
        bodies.push_back(world.add(d));
        ASSERT_NE(bodies.back(), khy::RigidWorld::kNoBody);
    }
    EXPECT_EQ(world.sharedShapeCount(), 1u);
    const khy::DistanceMap map = khy::DistanceMap::bake(r.points, r.indices, 32, 0.03f);
    const std::vector<glm::vec3> feel = khy::DistanceMap::shellPoints(r.points, r.indices, 0.02f);
    // While they tumble onto each other too: a ring that is hit see-saws up into the ring that hits it (30 mm for a
    // frame before every near point counted in the step of a hit, 5 mm since).
    // The deepest any two rings overlap in a frame is set by how hard they met: a discrete step cannot stop two bodies closing at v
    // before they have moved v / 60 m in the frame (v: the centres' closing speed plus what the 0.24 m rims turn at). So the claim is that no pair is ever deeper than it closed in that frame (plus 8
    // mm), which holds on every platform; the old fixed 12 mm only held for the one tumble the first machine happened to roll (G524:
    // a float step of noise in the ring's corners makes the tumble differ, and impacts of 2 to 4 m/s overlap by 20 to 30 mm).
    float deepestEver = 0.0f, worstExcess = -1.0f, deepestSpeed = 0.0f;
    int deepestAt = 0;
    for (int i = 0; i < 600; ++i) {
        std::vector<float> closing(bodies.size() * bodies.size(), 0.0f);
        for (size_t a = 0; a < bodies.size(); ++a)
            for (size_t b = 0; b < bodies.size(); ++b)
                if (a != b) closing[a * bodies.size() + b] = glm::length(world.velocity(bodies[a]) - world.velocity(bodies[b])) +
                                                     0.24f * (glm::length(world.angularVelocity(bodies[a])) + glm::length(world.angularVelocity(bodies[b]))); // the rims turn at 0.24 m x the spin
        world.step(1.0f / 60.0f);
        for (size_t a = 0; a < bodies.size(); ++a)
            for (size_t b = 0; b < bodies.size(); ++b)
                if (a != b) {
                    const float d = khy::DistanceMap::deepestInside(feel, world.transform(bodies[a]), map, world.transform(bodies[b]));
                    const float allowed = closing[a * bodies.size() + b] / 60.0f;
                    worstExcess = std::max(worstExcess, d - allowed);
                    if (std::getenv("KHY_TEST_VERBOSE") && d - allowed > 0.003f)
                        std::printf("[distance map] step %d pair %zu,%zu: overlap %.2f mm, closing %.3f m/s (allowed %.2f mm), speeds %.2f %.2f, spins %.2f %.2f, y %.3f %.3f\n", i, a, b, double(d) * 1000.0,
                                    double(closing[a * bodies.size() + b]), double(allowed) * 1000.0, double(glm::length(world.velocity(bodies[a]))), double(glm::length(world.velocity(bodies[b]))),
                                    double(glm::length(world.angularVelocity(bodies[a]))), double(glm::length(world.angularVelocity(bodies[b]))), double(world.position(bodies[a]).y), double(world.position(bodies[b]).y));
                    if (d > deepestEver) {
                        deepestEver = d;
                        deepestAt = i;
                        deepestSpeed = closing[a * bodies.size() + b];
                    }
                }
    }
    std::printf("[distance map] rings: deepest overlap at any frame %.2f mm (at step %d, closing %.2f m/s); the most past what the frame closed %.2f mm (limit 8)\n",
                double(deepestEver) * 1000.0, deepestAt, double(deepestSpeed), double(worstExcess) * 1000.0);
    EXPECT_LT(worstExcess, 0.008f) << "a pair of rings was deeper in each other than they closed in the frame: a touch was missed (m)";
    float deepest = 0.0f;
    for (size_t a = 0; a < bodies.size(); ++a) {
        EXPECT_LT(glm::length(world.velocity(bodies[a])), 0.05f) << "ring " << a << " still moves";
        EXPECT_GT(world.position(bodies[a]).y, 0.03f) << "ring " << a << " went into the floor";
        for (size_t b = 0; b < bodies.size(); ++b)
            if (a != b) deepest = std::max(deepest, khy::DistanceMap::deepestInside(feel, world.transform(bodies[a]), map, world.transform(bodies[b])));
    }
    std::printf("[distance map] rings at rest: deepest overlap %.2f mm (limit 10)\n", double(deepest) * 1000.0);
    EXPECT_LT(deepest, 0.01f) << "deepest overlap of two rings (m)";
}

TEST(DistanceMapBodies, ARayGoesThroughTheHoleAndHitsTheTube) {
    const TriMesh r = ring(0.3f, 0.06f);
    khy::RigidWorld world(quiet());
    khy::RigidWorld::BodyDesc d = bodyOf(r, khy::RigidWorld::Shape::DistanceMap, {0.0f, 1.0f, 0.0f});
    const auto body = world.add(d);
    ASSERT_NE(body, khy::RigidWorld::kNoBody);
    const khy::RigidWorld::RayHit through = world.raycast({0.0f, 2.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.0f);
    EXPECT_FALSE(through.hit);
    const khy::RigidWorld::RayHit tube = world.raycast({0.3f, 2.0f, 0.0f}, {0.0f, -1.0f, 0.0f}, 3.0f);
    ASSERT_TRUE(tube.hit);
    EXPECT_EQ(tube.body, body);
    EXPECT_NEAR(tube.point.y, 1.06f, 0.01f);
}

namespace {

// An outline in the (distance from the axis, height) plane turned round the y axis. closedLoop: the last point joins
// the first (a tube); otherwise the outline starts and ends on the axis (a cup).
TriMesh lathe(const std::vector<glm::vec2>& outline, bool closedLoop, int around) {
    TriMesh s;
    const int n = int(outline.size());
    std::vector<std::vector<uint32_t>> at(static_cast<size_t>(n), std::vector<uint32_t>(static_cast<size_t>(around)));
    for (int i = 0; i < n; ++i) {
        if (!closedLoop && (i == 0 || i == n - 1)) {
            s.points.push_back({0.0f, outline[size_t(i)].y, 0.0f});
            for (int j = 0; j < around; ++j) at[size_t(i)][size_t(j)] = uint32_t(s.points.size() - 1);
            continue;
        }
        for (int j = 0; j < around; ++j) {
            const float a = 6.2831853f * float(j) / float(around);
            at[size_t(i)][size_t(j)] = uint32_t(s.points.size());
            s.points.push_back({outline[size_t(i)].x * std::cos(a), outline[size_t(i)].y, outline[size_t(i)].x * std::sin(a)});
        }
    }
    const int segments = closedLoop ? n : n - 1;
    for (int i = 0; i < segments; ++i) {
        const int i1 = (i + 1) % n;
        for (int j = 0; j < around; ++j) {
            const int j1 = (j + 1) % around;
            const uint32_t p00 = at[size_t(i)][size_t(j)], p10 = at[size_t(i1)][size_t(j)], p01 = at[size_t(i)][size_t(j1)], p11 = at[size_t(i1)][size_t(j1)];
            if (p00 != p01)
                for (uint32_t x : {p00, p10, p01}) s.indices.push_back(x);
            if (p10 != p11)
                for (uint32_t x : {p10, p11, p01}) s.indices.push_back(x);
        }
    }
    return s;
}

} // namespace

// One fast thing thrown at one resting thing, a hundred times (cups, dumbbells, rings and tubes in every pairing), at
// the 14 m/s of a 10 m fall. On Kees's PC (30 Nov 2026) the demo's pile ended with a tube hooked 38 mm through a ring:
// a fast cup or tube was only path-checked when it moved most of its WIDTH in one step, and its wall is a fifth of
// that (DistanceMap::deepest is now what the path check goes by).
// The second cause was the rule "one plane per pair": two spots pushing different ways got one direction that was right
// for neither (Settings::mapOnePlane, now off). Of these 100 throws 8 ended hooked at first, 2 after the path check
// fix, none with every touch keeping its own direction.
// At 14 m/s 1 in 100 still ended hooked (a thing that turns hard after its first touch is not path-checked for the
// turning) until map bodies looked one step ahead; the throws are at 14 m/s since. Known and not fixed: at 20 m/s 1 in
// 100 (a cup on a cup).
namespace {
// 100 throws of one thing at one resting thing at `speed` m/s, the thrown one spinning at `spin` rad/s about a random
// axis, with `steps` physics steps a frame: how many end hooked (deeper than 8 mm), and which.
int hookedThrows(float speed, float spin, int steps, std::string& which, uint32_t seed = 7u) {
    const float h = 0.21f, w = 0.42f * 0.22f;
    std::vector<glm::vec2> round;
    for (int j = 0; j < 12; ++j) {
        const float b = 6.2831853f * float(j) / 12.0f;
        round.push_back({0.17f + 0.045f * std::cos(b), 0.045f * std::sin(b)});
    }
    const TriMesh shapes[4] = {lathe({{0.0f, -0.13f}, {0.15f, -0.13f}, {0.15f, 0.13f}, {0.12f, 0.13f}, {0.12f, -0.10f}, {0.0f, -0.10f}}, false, 20),
                               lathe({{0.0f, -h}, {0.11f, -h}, {0.11f, -h + w}, {0.035f, -h + w}, {0.035f, h - w}, {0.11f, h - w}, {0.11f, h}, {0.0f, h}}, false, 16),
                               lathe(round, true, 20), lathe({{0.10f, -0.15f}, {0.14f, -0.15f}, {0.14f, 0.15f}, {0.10f, 0.15f}}, true, 20)};
    const char* names[4] = {"cup", "dumbbell", "ring", "tube"};
    khy::DistanceMap maps[4];
    std::vector<glm::vec3> feel[4];
    for (int k = 0; k < 4; ++k) {
        maps[k] = khy::DistanceMap::bake(shapes[k].points, shapes[k].indices, 48, 0.03f);
        feel[k] = khy::DistanceMap::shellPoints(shapes[k].points, shapes[k].indices, 0.025f);
    }
    khy::RigidWorld::Settings s = quiet();
    s.maxBodies = 65536; // the room for touches is a quarter of this
    s.stepsPerFrame = steps;
    s.contactMemory = 0.005f;
    s.overlapAllowed = 0.001f;
    khy::RigidWorld world(s);
    floorOf(world);
    uint32_t rng = seed;
    auto random01 = [&] {
        rng = rng * 1664525u + 1013904223u;
        return float(rng >> 8) / float(1u << 24);
    };
    std::vector<khy::RigidWorld::BodyId> lower, upper;
    std::vector<int> lowerKind, upperKind;
    const int trials = 100;
    for (int i = 0; i < trials; ++i) {
        const glm::vec3 base(float(i % 10) * 2.0f - 9.0f, 0.0f, float(i / 10) * 2.0f - 9.0f);
        const int a = i % 4, b = (i / 4) % 4;
        khy::RigidWorld::BodyDesc d = bodyOf(shapes[a], khy::RigidWorld::Shape::DistanceMap, base + glm::vec3(0.0f, 0.16f, 0.0f));
        d.shareKey = names[a];
        d.mapPointSpacing = 0.025f;
        d.density = 1000.0f;
        if (a == 1) d.rotation = glm::angleAxis(1.5708f, glm::vec3(1.0f, 0.0f, 0.0f)); // the dumbbell lies down
        lower.push_back(world.add(d));
        lowerKind.push_back(a);
        const float dx = (random01() - 0.5f) * 0.3f, dz = (random01() - 0.5f) * 0.3f, angle = random01() * 6.28f;
        const float ax = random01() - 0.5f, ay = random01() - 0.5f, az = random01() - 0.5f;
        khy::RigidWorld::BodyDesc u = bodyOf(shapes[b], khy::RigidWorld::Shape::DistanceMap, base + glm::vec3(dx, 1.2f, dz));
        u.shareKey = names[b];
        u.mapPointSpacing = 0.025f;
        u.density = 1000.0f;
        u.rotation = glm::angleAxis(angle, glm::normalize(glm::vec3(ax, ay, az) + glm::vec3(1e-3f)));
        u.velocity = {0.0f, -speed, 0.0f};
        if (spin > 0.0f) u.angularVelocity = glm::normalize(glm::vec3(random01() - 0.5f, random01() - 0.5f, random01() - 0.5f) + glm::vec3(1e-3f)) * spin;
        upper.push_back(world.add(u));
        upperKind.push_back(b);
    }
    for (int t = 0; t < 240; ++t) world.step(1.0f / 60.0f);
    int hooked = 0;
    for (size_t i = 0; i < size_t(trials); ++i) {
        const float d = std::max(khy::DistanceMap::deepestInside(feel[upperKind[i]], world.transform(upper[i]), maps[lowerKind[i]], world.transform(lower[i])),
                                 khy::DistanceMap::deepestInside(feel[lowerKind[i]], world.transform(lower[i]), maps[upperKind[i]], world.transform(upper[i])));
        if (d > 0.008f) {
            ++hooked;
            which += std::string(names[upperKind[i]]) + " on " + names[lowerKind[i]] + ", ";
        }
    }
    return hooked;
}
} // namespace

TEST(DistanceMapBodies, AFastCupDoesNotEndHookedThroughWhatItHits) {
    std::string which;
    const int hooked = hookedThrows(14.0f, 0.0f, 2, which);
    EXPECT_EQ(hooked, 0) << "of 100 throws ended hooked (deeper than 8 mm): " << which;
}

// The turning: a thing thrown fast AND spinning (a tumbling tube, a thrown ring). The path check follows the straight
// path only; what sees the turning is the look one step ahead, which counts each point's own speed, spin included.
// Measured, not asserted beyond what holds (report section 59).
TEST(DistanceMapBodies, ASpinningThrowDoesNotEndHooked) {
    std::string which;
    EXPECT_EQ(hookedThrows(14.0f, 20.0f, 2, which), 0) << "of 100 spinning throws at 14 m/s, 20 rad/s ended hooked: " << which;
}

TEST(DistanceMapBench, DISABLED_FastSpinningThrows) {
    for (const int steps : { 2, 4 })
        for (const float speed : { 8.0f, 14.0f, 20.0f, 30.0f })
            for (const float spin : { 0.0f, 10.0f, 20.0f, 40.0f }) {
                int total = 0;
                std::string which;
                for (const uint32_t seed : { 7u, 11u, 23u }) total += hookedThrows(speed, spin, steps, which, seed);
                std::printf("[throws] %d steps a frame, %4.0f m/s, spin %4.0f rad/s: %2d of 300 ended hooked  %s\n", steps, double(speed), double(spin), total, which.c_str());
            }
}

// A crate dropped edge first on a ring: the edge lands between two of the ring's points with both its corners far
// outside, so only the edge itself can be felt. Before the crate's edges were walked through the map (30 Nov 2026) the
// demo's pile had crate edges 10 to 12 mm in round sides. In these twelve drops the deepest moment while landing was
// 6.5 mm without the edges and was 4.8 mm with them; 5.9 mm since map bodies look a step ahead at wraps too (which
// costs a millimetre here and saves 17 mm on a fast landing, see ACratesEdgeDoesNotCutIntoACupsRim).
TEST(DistanceMapBodies, ACratesEdgeDoesNotSinkIntoARoundSide) {
    const TriMesh r = ring(0.17f, 0.045f, 20, 12);
    TriMesh crate;
    for (int i = 0; i < 8; ++i) crate.points.push_back({(i & 1) ? 0.13f : -0.13f, (i & 2) ? 0.10f : -0.10f, (i & 4) ? 0.16f : -0.16f});
    crate.indices = {0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    khy::RigidWorld::Settings s = quiet();
    s.stepsPerFrame = 2;
    s.contactMemory = 0.005f;
    s.overlapAllowed = 0.001f;
    khy::RigidWorld world(s);
    floorOf(world);
    const khy::DistanceMap map = khy::DistanceMap::bake(r.points, r.indices, 48, 0.03f);
    const std::vector<glm::vec3> feel = khy::DistanceMap::shellPoints(crate.points, crate.indices, 0.01f);
    float deepest = 0.0f;
    std::vector<khy::RigidWorld::BodyId> rings, crates;
    for (int i = 0; i < 12; ++i) { // twelve drops side by side, the edge at a different spot along the ring each time
        const glm::vec3 base(float(i) * 1.5f - 8.0f, 0.0f, 0.0f);
        khy::RigidWorld::BodyDesc d = bodyOf(r, khy::RigidWorld::Shape::DistanceMap, base + glm::vec3(0.0f, 0.046f, 0.0f));
        d.shareKey = "ring";
        d.mapPointSpacing = 0.025f;
        d.density = 4000.0f;
        const auto ringBody = world.add(d);
        khy::RigidWorld::BodyDesc c = bodyOf(crate, khy::RigidWorld::Shape::ConvexHull, base + glm::vec3(0.17f + 0.004f * float(i), 0.36f, 0.0f));
        c.shareKey = "crate";
        c.density = 3000.0f;
        c.rotation = glm::angleAxis(0.7854f, glm::vec3(0.0f, 0.0f, 1.0f)) * glm::angleAxis(0.26f * float(i), glm::vec3(0.0f, 1.0f, 0.0f)); // an edge down

        const auto crateBody = world.add(c);
        ASSERT_NE(ringBody, khy::RigidWorld::kNoBody);
        ASSERT_NE(crateBody, khy::RigidWorld::kNoBody);
        rings.push_back(ringBody);
        crates.push_back(crateBody);
    }
    // Looked at while it lands and tips over, not only at the end.
    for (int t = 0; t < 90; ++t) {
        world.step(1.0f / 60.0f);
        for (size_t i = 0; i < rings.size(); ++i)
            deepest = std::max(deepest, khy::DistanceMap::deepestInside(feel, world.transform(crates[i]), map, world.transform(rings[i])));
    }
    EXPECT_LT(deepest, 0.0065f) << "a crate's edge sat this deep (m) in a ring while landing on it";
}

// Rings dropped a little tilted over a pole land on one side, flip about it, and their far side swings into the ring
// below. Before map bodies looked one step ahead that left 25 to 38 mm overlap in the landing frame (and sometimes two
// rings hooked for good); with it 3 to 9.5 mm.
TEST(DistanceMapBodies, ARingLandingOnARingDoesNotSwingIntoIt) {
    const TriMesh r = ring(0.17f, 0.045f, 20, 12);
    const khy::DistanceMap map = khy::DistanceMap::bake(r.points, r.indices, 48, 0.03f);
    const std::vector<glm::vec3> feel = khy::DistanceMap::shellPoints(r.points, r.indices, 0.025f);
    for (uint32_t seed = 1; seed <= 4; ++seed) {
        khy::RigidWorld::Settings s = quiet();
        s.maxBodies = 65536;
        s.stepsPerFrame = 2;
        s.contactMemory = 0.005f;
        s.overlapAllowed = 0.001f;
        khy::RigidWorld world(s);
        floorOf(world);
        khy::RigidWorld::BodyDesc pole;
        pole.shape = khy::RigidWorld::Shape::Box;
        pole.motion = khy::RigidWorld::Motion::Static;
        pole.halfExtents = {0.03f, 0.45f, 0.03f};
        pole.position = {0.0f, 0.45f, 0.0f};
        world.add(pole);
        uint32_t rng = seed;
        const auto rnd = [&] {
            rng = rng * 1664525u + 1013904223u;
            return float(rng >> 8) / float(1u << 24);
        };
        std::vector<khy::RigidWorld::BodyId> rings;
        float worst = 0.0f;
        for (int t = 0; t < 600; ++t) {
            if (t % 99 == 30 && rings.size() < 5) {
                const float dx = (rnd() - 0.5f) * 0.03f, dz = (rnd() - 0.5f) * 0.03f, tilt = (rnd() - 0.5f) * 0.2f;
                khy::RigidWorld::BodyDesc d = bodyOf(r, khy::RigidWorld::Shape::Automatic, {dx, 1.5f, dz});
                d.shareKey = "ring";
                d.mapPointSpacing = 0.025f;
                d.density = 1000.0f;
                d.rotation = glm::angleAxis(tilt, glm::vec3(1, 0, 0));
                rings.push_back(world.add(d));
            }
            world.step(1.0f / 60.0f);
            for (size_t a = 0; a < rings.size(); ++a)
                for (size_t b = 0; b < rings.size(); ++b)
                    if (a != b) worst = std::max(worst, khy::DistanceMap::deepestInside(feel, world.transform(rings[a]), map, world.transform(rings[b])));
        }
        EXPECT_LT(worst, 0.015f) << "drop " << seed;
    }
}

// A crate dropped edge first across the rim of a standing cup, from 1 m (4.4 m/s). The edge crosses the 3 cm wall with
// both corners outside and moves more than the wall's thickness in a step: it sat 20.5 mm in the wall at the landing
// frame before map bodies looked a step ahead at wraps, 3.3 mm since. Past half the wall the way out points sideways
// and a loaded crate stays wedged, which is how a pile of 300 ended with a cup and a crate 12 to 20 mm in each other.
TEST(DistanceMapBodies, ACratesEdgeDoesNotCutIntoACupsRim) {
    const TriMesh cup = lathe({{0.0f, -0.13f}, {0.15f, -0.13f}, {0.15f, 0.13f}, {0.12f, 0.13f}, {0.12f, -0.10f}, {0.0f, -0.10f}}, false, 20);
    TriMesh crate;
    for (int i = 0; i < 8; ++i) crate.points.push_back({(i & 1) ? 0.13f : -0.13f, (i & 2) ? 0.10f : -0.10f, (i & 4) ? 0.16f : -0.16f});
    crate.indices = {0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4, 2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    const khy::DistanceMap cupMap = khy::DistanceMap::bake(cup.points, cup.indices, 48, 0.03f), crateMap = khy::DistanceMap::bake(crate.points, crate.indices, 48, 0.03f);
    const std::vector<glm::vec3> crateFeel = khy::DistanceMap::shellPoints(crate.points, crate.indices, 0.01f);
    const std::vector<glm::vec3> cupFeel = khy::DistanceMap::shellPoints(cup.points, cup.indices, 0.01f);
    khy::RigidWorld::Settings s = quiet();
    s.maxBodies = 65536;
    s.stepsPerFrame = 2;
    s.contactMemory = 0.005f;
    s.overlapAllowed = 0.001f;
    khy::RigidWorld world(s);
    floorOf(world);
    std::vector<khy::RigidWorld::BodyId> cups, crates;
    for (int i = 0; i < 16; ++i) { // sixteen drops side by side, the edge turned and shifted a little each time
        const glm::vec3 base(float(i) * 1.5f - 12.0f, 0.0f, 0.0f);
        khy::RigidWorld::BodyDesc d = bodyOf(cup, khy::RigidWorld::Shape::Automatic, base + glm::vec3(0.0f, 0.131f, 0.0f));
        d.shareKey = "cup";
        d.mapPointSpacing = 0.025f;
        d.density = 8000.0f;
        cups.push_back(world.add(d));
        khy::RigidWorld::BodyDesc c = bodyOf(crate, khy::RigidWorld::Shape::ConvexHull, base + glm::vec3(0.02f * float(i % 4) - 0.03f, 1.402f, 0.0f));
        c.shareKey = "crate";
        c.density = 3000.0f;
        c.rotation = glm::angleAxis(0.4f * float(i), glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(0.7854f + 0.05f * float(i % 3), glm::vec3(0.0f, 0.0f, 1.0f));
        crates.push_back(world.add(c));
        ASSERT_NE(cups.back(), khy::RigidWorld::kNoBody);
        ASSERT_NE(crates.back(), khy::RigidWorld::kNoBody);
    }
    float deepest = 0.0f;
    for (int t = 0; t < 120; ++t) {
        world.step(1.0f / 60.0f);
        for (size_t i = 0; i < cups.size(); ++i)
            deepest = std::max({deepest, khy::DistanceMap::deepestInside(crateFeel, world.transform(crates[i]), cupMap, world.transform(cups[i])),
                                khy::DistanceMap::deepestInside(cupFeel, world.transform(cups[i]), crateMap, world.transform(crates[i]))});
    }
    EXPECT_LT(deepest, 0.010f) << "a crate's edge sat this deep (m) in a cup's rim while landing on it";
}

// Cloth on the real faces (Settings::mapClothOnFaces): a sheet laid over a bowl or a ring. On the hull it lies on an
// invisible lid; on the real faces it sinks in as it does on a static mesh.
namespace {

// A bowl standing on the floor: half a hollow ball of radius R with a wall this thick, open at the top (y = R).
TriMesh bowl(float R, float wall, int around = 32, int arc = 12) {
    TriMesh m;
    std::vector<glm::vec2> profile; // (distance from the axis, height), a closed loop
    for (int i = 0; i <= arc; ++i) { // outside, bottom to rim
        const float a = glm::radians(-88.0f + 88.0f * float(i) / float(arc));
        profile.push_back({R * std::cos(a), R * std::sin(a)});
    }
    for (int i = 0; i <= arc; ++i) { // inside, rim to bottom
        const float a = glm::radians(0.0f - 88.0f * float(i) / float(arc));
        profile.push_back({(R - wall) * std::cos(a), (R - wall) * std::sin(a)});
    }
    const int n = int(profile.size());
    for (int i = 0; i < around; ++i)
        for (int j = 0; j < n; ++j) {
            const float a = 6.2831853f * float(i) / float(around);
            m.points.push_back({profile[size_t(j)].x * std::cos(a), profile[size_t(j)].y + R, profile[size_t(j)].x * std::sin(a)});
        }
    for (int i = 0; i < around; ++i)
        for (int j = 0; j < n; ++j) {
            const uint32_t p00 = uint32_t(i * n + j), p10 = uint32_t(((i + 1) % around) * n + j);
            const uint32_t p01 = uint32_t(i * n + (j + 1) % n), p11 = uint32_t(((i + 1) % around) * n + (j + 1) % n);
            for (uint32_t x : {p00, p01, p10, p10, p01, p11}) m.indices.push_back(x);
        }
    return m;
}

struct SheetRun {
    double ms = 0.0, worst = 0.0;
    float middle = 0.0f, deepest = 0.0f;
    int inside = 0;
};

// kind 0: cloth on the hull (as before), 1: on the real faces, 2: the same model as a static mesh.
SheetRun sheetOver(const TriMesh& model, const khy::DistanceMap& truth, float top, int kind, int grid, khy::ClothProtection protection, int steps = 480) {
    khy::RigidWorld::Settings s = quiet();
    s.mapClothOnFaces = kind != 0;
    khy::RigidWorld w(s);
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(10.0f, 0.5f, 10.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
    khy::RigidWorld::BodyDesc d = bodyOf(model, kind == 2 ? khy::RigidWorld::Shape::Mesh : khy::RigidWorld::Shape::DistanceMap, {0.0f, 0.0f, 0.0f});
    d.motion = kind == 2 ? khy::RigidWorld::Motion::Static : khy::RigidWorld::Motion::Dynamic;
    d.density = 3000.0f;
    const auto body = w.add(d);
    khy::ClothDesc c;
    c.mesh = khy::clothGrid({0.0f, top + 0.1f, 0.0f}, 1.2f, 1.2f, grid, grid, {1, 0, 0}, {0, 0, 1});
    c.fabric = khy::clothFabric("cotton");
    c.protection = protection;
    const auto cloth = w.addCloth(c);
    SheetRun r;
    for (int i = 0; i < steps; ++i) {
        const auto t0 = std::chrono::steady_clock::now();
        w.step(1.0f / 60.0f);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        r.ms += ms / double(steps);
        r.worst = std::max(r.worst, ms);
    }
    std::vector<glm::vec3> p;
    w.clothPositions(cloth, p);
    const glm::mat4 back = glm::inverse(w.transform(body));
    for (const glm::vec3& v : p) {
        float distance = 0.0f;
        if (!truth.sample(glm::vec3(back * glm::vec4(v, 1.0f)), distance) || distance >= 0.0f) continue;
        ++r.inside;
        r.deepest = std::max(r.deepest, -distance);
    }
    r.middle = p[khy::toIndex(grid * (grid / 2) + grid / 2)].y;
    return r;
}

} // namespace

TEST(DistanceMap, ASheetSinksIntoABowlOnItsRealFaces) {
    const float R = 0.4f;
    const TriMesh b = bowl(R, 0.04f);
    ASSERT_TRUE(khy::DistanceMap::closed(b.indices));
    const khy::DistanceMap truth = khy::DistanceMap::bake(b.points, b.indices, 96, 0.1f);
    const SheetRun hull = sheetOver(b, truth, R, 0, 25, khy::ClothProtection::Basic, 300), faces = sheetOver(b, truth, R, 1, 25, khy::ClothProtection::Basic, 300),
                   mesh = sheetOver(b, truth, R, 2, 25, khy::ClothProtection::Basic, 300);
    std::printf("[sheet over a bowl, rim at %.2f m] its middle: on the hull %.3f m, on the real faces %.3f, on a static mesh %.3f; points inside the bowl's wall: %d / %d / %d\n",
                double(R), double(hull.middle), double(faces.middle), double(mesh.middle), hull.inside, faces.inside, mesh.inside);
    EXPECT_GT(hull.middle, R - 0.01f) << "on the hull the sheet should lie on the lid: the test proves nothing";
    EXPECT_LT(faces.middle, R - 0.03f) << "the sheet should sink into the bowl";
    EXPECT_NEAR(faces.middle, mesh.middle, 0.02f) << "as deep as on the bowl's own faces";
    EXPECT_LT(faces.deepest, 0.002f) << "and not into its wall";
}

// Measures, checks nothing: khy_tests --gtest_also_run_disabled_tests --gtest_filter='ClothBench.DISABLED_SheetOnShapes'
TEST(ClothBench, DISABLED_SheetOnShapes) {
    const float R = 0.4f;
    const TriMesh b = bowl(R, 0.04f);
    TriMesh r = ring(0.35f, 0.06f, 32, 16);
    for (glm::vec3& p : r.points) p.y += 0.06f;
    const khy::DistanceMap truthB = khy::DistanceMap::bake(b.points, b.indices, 128, 0.1f), truthR = khy::DistanceMap::bake(r.points, r.indices, 128, 0.1f);
    const char* names[3] = {"hull (as before)", "real faces", "static mesh"};
    for (int thing = 0; thing < 2; ++thing)
        for (int full = 0; full < 2; ++full)
            for (int grid : {25, 49})
                for (int kind = 0; kind < 3; ++kind) {
                    SheetRun best;
                    best.ms = 1e9;
                    for (int go = 0; go < 3; ++go) { // the quietest of three runs
                        const SheetRun run = sheetOver(thing ? r : b, thing ? truthR : truthB, thing ? 0.12f : R, kind, grid, full ? khy::ClothProtection::Full : khy::ClothProtection::Basic);
                        if (run.ms < best.ms) best = run;
                    }
                    std::printf("[sheet %dx%d over a %s, protection %s] cloth on %-16s: %.3f ms a step (worst %.2f), middle at %.3f m, points inside the thing %d (deepest %.1f mm)\n", grid,
                                grid, thing ? "ring" : "bowl", full ? "full" : "basic", names[kind], best.ms, best.worst, double(best.middle), best.inside, double(best.deepest * 1000.0f));
                }
}

// RigidWorld::touchView: what each surface point of an exact shape does. A ring lying on another ring: a few points
// touch, most were never asked; far from everything all are skipped; a body without an exact shape says so.
TEST(DistanceMap, TheTouchViewShowsWhichPointsWereAskedAndWhichTouch) {
    using View = khy::RigidWorld::TouchViewPoint;
    khy::RigidWorld::Settings s;
    s.threads = 0;
    khy::RigidWorld w(s);
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(5.0f, 0.5f, 5.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    const auto floor = w.add(g);
    const TriMesh r = ring(0.30f, 0.08f);
    const auto under = w.add(bodyOf(r, khy::RigidWorld::Shape::DistanceMap, {0.0f, 0.09f, 0.0f}));
    const auto top = w.add(bodyOf(r, khy::RigidWorld::Shape::DistanceMap, {0.25f, 0.30f, 0.0f}));
    const auto alone = w.add(bodyOf(r, khy::RigidWorld::Shape::DistanceMap, {3.0f, 0.09f, 0.0f}));
    for (int i = 0; i < 180; ++i) w.step(1.0f / 60.0f);

    std::vector<View> view;
    ASSERT_TRUE(w.touchView(top, view));
    ASSERT_GT(view.size(), 100u);
    size_t count[4] = {0, 0, 0, 0};
    for (const View& p : view) {
        ++count[size_t(p.state)];
        if (p.state == View::State::Touch) {
            EXPECT_LT(p.gap, 0.03f);
            EXPECT_NEAR(glm::length(p.out), 1.0f, 1e-3f);
            EXPECT_LT(glm::distance(p.at, w.position(under)), 0.30f + 0.08f + 0.05f); // on the ring under it
        }
    }
    EXPECT_GE(count[3], 1u);                    // it touches
    EXPECT_LT(count[3], view.size() / 5);       // at a few spots
    EXPECT_GT(count[0], view.size() / 2);       // and most points were never asked
    const glm::vec3 first = view[0].at;
    ASSERT_TRUE(w.touchView(top, view));
    EXPECT_EQ(view[0].at, first); // the same order every call

    ASSERT_TRUE(w.touchView(alone, view));
    for (const View& p : view) EXPECT_EQ(p.state, View::State::Skipped);
    EXPECT_FALSE(w.touchView(floor, view));
    EXPECT_TRUE(view.empty());
}

// Hair on the real faces of a head (research/contact-theory.md, section 46). Guide strands are Jolt soft bodies as
// cloth is, so Settings::mapClothOnFaces covers them: every guide point reads the head's distance map.
namespace {

// A bust round its head's centre: skull (a ball of 0.1 m), neck, shoulders, with a nose, two ears and a chin.
TriMesh bust(int around = 48) {
    std::vector<glm::vec2> profile; // (from the axis, height), top to bottom, the two ends on the axis left out
    for (int i = 1; i <= 20; ++i) { // skull, down to where the neck starts
        const float a = glm::radians(150.0f * float(i) / 20.0f);
        profile.push_back({0.1f * std::sin(a), 0.1f * std::cos(a)});
    }
    for (int i = 1; i <= 4; ++i) profile.push_back({0.05f, -0.0866f - 0.02f * float(i)}); // neck
    for (int i = 1; i <= 8; ++i) { // out to the shoulders
        const float a = glm::radians(90.0f * float(i) / 8.0f);
        profile.push_back({0.05f + 0.15f * std::sin(a), -0.1666f - 0.06f * (1.0f - std::cos(a))});
    }
    profile.push_back({0.2f, -0.30f});
    const int n = int(profile.size());
    TriMesh m;
    for (int i = 0; i < around; ++i)
        for (int j = 0; j < n; ++j) {
            const float a = 6.2831853f * float(i) / float(around);
            glm::vec3 p{profile[size_t(j)].x * std::sin(a), profile[size_t(j)].y, profile[size_t(j)].x * std::cos(a)};
            if (p.y < -0.1666f) p.z *= glm::mix(1.0f, 0.4f, std::min(1.0f, (-0.1666f - p.y) / 0.03f)); // shoulders are wide, not deep
            const auto bump = [&p](const glm::vec3& at, float width, const glm::vec3& push) {
                const glm::vec3 d = p - at;
                p += push * std::exp(-glm::dot(d, d) / (width * width));
            };
            bump({0.0f, -0.01f, 0.1f}, 0.022f, {0.0f, 0.0f, 0.03f});   // nose
            bump({0.0f, -0.075f, 0.07f}, 0.03f, {0.0f, -0.01f, 0.025f}); // chin
            bump({0.1f, 0.0f, 0.0f}, 0.025f, {0.025f, 0.0f, 0.0f});     // ears
            bump({-0.1f, 0.0f, 0.0f}, 0.025f, {-0.025f, 0.0f, 0.0f});
            m.points.push_back(p);
        }
    const uint32_t top = uint32_t(m.points.size());
    m.points.push_back({0.0f, 0.1f, 0.0f});
    const uint32_t bottom = uint32_t(m.points.size());
    m.points.push_back({0.0f, -0.30f, 0.0f});
    for (int i = 0; i < around; ++i) {
        const uint32_t a = uint32_t(i * n), b = uint32_t(((i + 1) % around) * n);
        for (uint32_t x : {top, a, b}) m.indices.push_back(x);
        for (int j = 0; j + 1 < n; ++j)
            for (uint32_t x : {a + uint32_t(j), a + uint32_t(j) + 1, b + uint32_t(j), b + uint32_t(j), a + uint32_t(j) + 1, b + uint32_t(j) + 1}) m.indices.push_back(x);
        for (uint32_t x : {a + uint32_t(n - 1), bottom, b + uint32_t(n - 1)}) m.indices.push_back(x);
    }
    return m;
}

struct HairRun {
    double ms = 0.0, worst = 0.0;
    int inside = 0;       // most guide points inside the real bust by more than 1 mm in one frame
    float deepest = 0.0f; // m
    size_t points = 0;
};

// way 0: a ball for the head and capsules for the neck and the shoulders; 1: the bust's exact shape; 2: the bust's wrap.
HairRun hairOnBust(const TriMesh& model, const khy::DistanceMap& truth, int way, int guides, const char* style, bool moving) {
    const bool usual = way == 0;
    khy::RigidWorld::Settings s = quiet();
    
    khy::RigidWorld w(s);
    const glm::vec3 centre{0.0f, 1.62f, 0.0f}, neck{0.0f, 1.5f, 0.0f};
    struct Part {
        khy::RigidWorld::BodyId body;
        glm::vec3 at;   // from the head's centre
        glm::quat turn; // its own
    };
    std::vector<Part> parts;
    const auto add = [&](khy::RigidWorld::BodyDesc b, const glm::vec3& at, const glm::quat& turn) {
        b.motion = khy::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        b.position = centre + at;
        b.rotation = turn;
        parts.push_back({w.add(b), at, turn});
    };
    if (usual) {
        khy::RigidWorld::BodyDesc head;
        head.shape = khy::RigidWorld::Shape::Sphere;
        head.radius = 0.1f;
        add(head, glm::vec3(0.0f), glm::quat(1, 0, 0, 0));
        khy::RigidWorld::BodyDesc throat;
        throat.shape = khy::RigidWorld::Shape::Capsule;
        throat.radius = 0.05f;
        throat.halfHeight = 0.05f;
        add(throat, {0.0f, -0.125f, 0.0f}, glm::quat(1, 0, 0, 0));
        khy::RigidWorld::BodyDesc shoulders;
        shoulders.shape = khy::RigidWorld::Shape::Capsule;
        shoulders.radius = 0.06f;
        shoulders.halfHeight = 0.14f;
        add(shoulders, {0.0f, -0.235f, 0.0f}, glm::angleAxis(1.5708f, glm::vec3(0, 0, 1)));
    } else {
        // 1: the exact shape (cloth and hair read its map); 2: the same model as a triangle mesh, the usual exact way.
        add(bodyOf(model, way == 1 ? khy::RigidWorld::Shape::DistanceMap : khy::RigidWorld::Shape::Mesh, centre), glm::vec3(0.0f), glm::quat(1, 0, 0, 0));
    }
    khy::HairDesc desc;
    desc.style = khy::hairStyle(style);
    khy::hairScalp(desc, centre, 0.1f, guides);
    const auto hair = w.addHair(desc);
    // Strands that grow out of an ear (the scalp is a ball, the ears stand out of it) start inside: not counted.
    const int per = khy::hairStrandVertices(desc.style);
    std::vector<char> counted(desc.roots.size(), 1);
    for (size_t g = 0; g < desc.roots.size(); ++g) {
        float distance = 0.0f;
        if (truth.sample(desc.roots[g] - centre, distance) && distance < -0.002f) counted[g] = 0;
    }
    HairRun r;
    std::vector<glm::vec3> p;
    const int steps = 360;
    float t = 0.0f;
    for (int i = 0; i < steps; ++i) {
        t += 1.0f / 60.0f;
        glm::mat4 m(1.0f);
        if (moving) { // turns and nods about the neck, wind from behind blows the hair at the face
            const glm::quat q = glm::angleAxis(0.9f * std::sin(t * 2.5f), glm::vec3(0, 1, 0)) * glm::angleAxis(0.3f * std::sin(t * 1.7f), glm::vec3(1, 0, 0));
            m = glm::translate(glm::mat4(1.0f), neck) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -neck);
            for (const Part& part : parts) w.moveKinematic(part.body, glm::vec3(m * glm::vec4(centre + part.at, 1.0f)), q * part.turn, 1.0f / 60.0f);
            w.setHairJoint(hair, m);
            w.setWind(glm::vec3(0.0f, 0.0f, 4.0f));
        }
        const auto t0 = std::chrono::steady_clock::now();
        w.step(1.0f / 60.0f);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        r.ms += ms / double(steps);
        r.worst = std::max(r.worst, ms);
        if (i < 60) continue; // the hair falls into place first
        w.hairPositions(hair, p);
        r.points = p.size();
        const glm::mat4 back = glm::inverse(m * glm::translate(glm::mat4(1.0f), centre));
        int inside = 0;
        for (size_t k = 0; k < p.size(); ++k) {
            if (!counted[k / size_t(per)] || k % size_t(per) < 2) continue; // the root and the follicle sit in the skin
            float distance = 0.0f;
            if (!truth.sample(glm::vec3(back * glm::vec4(p[k], 1.0f)), distance) || distance >= -0.001f) continue;
            ++inside;
            r.deepest = std::max(r.deepest, -distance);
        }
        r.inside = std::max(r.inside, inside);
    }
    return r;
}

} // namespace

// Hair on a bust three ways. Holds what section 46 showed: on the real faces no guide point ends inside the head, with
// a ball and capsules hundreds do (nose, ears, chin, the slope of the shoulders). KHY_HAIR_TABLE=1 prints the whole
// table of the section (two styles, 160 and 1000 guides, the triangle mesh as the usual exact way; about a minute).
TEST(DistanceMap, HairOnTheRealFacesOfAHead) {
    const TriMesh model = bust();
    ASSERT_TRUE(khy::DistanceMap::closed(model.indices));
    const khy::DistanceMap truth = khy::DistanceMap::bake(model.points, model.indices, 96);
    for (int moving = 0; moving < 2; ++moving) {
        const HairRun usual = hairOnBust(model, truth, 0, 160, "long", moving != 0);
        const HairRun ours = hairOnBust(model, truth, 1, 160, "long", moving != 0);
        EXPECT_LE(ours.inside, 2) << "moving " << moving << ", deepest " << ours.deepest;
        EXPECT_LT(ours.deepest, 0.005f) << "moving " << moving;
        EXPECT_GT(usual.inside, 100) << "the bust no longer shows what a ball and capsules miss: the test proves nothing";
    }
    if (!std::getenv("KHY_HAIR_TABLE")) return;
    for (const char* style : {"long", "straight"})
        for (int guides : {160, 1000})
            for (int moving = 0; moving < 2; ++moving) {
                std::printf("[hair] %-8s %4d guides %-6s", style, guides, moving ? "moving" : "still");
                const char* names[3] = {"ball+capsules", "real faces", "triangle mesh"};
                for (int way = 0; way < 3; ++way) {
                    const HairRun r = hairOnBust(model, truth, way, guides, style, moving != 0);
                    std::printf(" | %s %.3f ms (worst %.2f), %d of %zu points inside, deepest %.1f mm", names[way], r.ms, r.worst, r.inside, r.points, double(r.deepest) * 1000.0);
                }
                std::printf("\n");
            }
}

// A shirt on a body that moves and then stands (research/contact-theory.md, section 47).
namespace {

// How far the body's skin is from its axis at this height below the head's centre, before the flattening.
const std::vector<glm::vec2>& bodyProfile() {
    static const std::vector<glm::vec2> profile = [] {
        std::vector<glm::vec2> p; // (from the axis, height), top to bottom
        for (int i = 1; i <= 20; ++i) {
            const float a = glm::radians(150.0f * float(i) / 20.0f);
            p.push_back({0.1f * std::sin(a), 0.1f * std::cos(a)});
        }
        for (int i = 1; i <= 4; ++i) p.push_back({0.05f, -0.0866f - 0.02f * float(i)});
        for (int i = 1; i <= 8; ++i) {
            const float a = glm::radians(90.0f * float(i) / 8.0f);
            p.push_back({0.05f + 0.15f * std::sin(a), -0.1666f - 0.06f * (1.0f - std::cos(a))});
        }
        for (const glm::vec2& q : {glm::vec2{0.2f, -0.30f}, {0.19f, -0.40f}, {0.165f, -0.50f}, {0.15f, -0.58f}, {0.16f, -0.66f}, {0.185f, -0.74f}, {0.185f, -0.80f}}) p.push_back(q);
        return p;
    }();
    return profile;
}
float bodyRadius(float y) {
    const std::vector<glm::vec2>& p = bodyProfile();
    for (size_t i = 0; i + 1 < p.size(); ++i)
        if (y <= p[i].y && y >= p[i + 1].y) return glm::mix(p[i].x, p[i + 1].x, (p[i].y - y) / std::max(1e-6f, p[i].y - p[i + 1].y));
    return y > p.front().y ? p.front().x : p.back().x;
}
float bodyDepth(float y) { return y < -0.1666f ? glm::mix(1.0f, 0.55f, std::min(1.0f, (-0.1666f - y) / 0.03f)) : 1.0f; } // a chest is wide, not deep

// Head, neck, shoulders, chest, waist and hips as one closed model round the head's centre.
TriMesh body(int around = 48) {
    const std::vector<glm::vec2>& profile = bodyProfile();
    const int n = int(profile.size());
    TriMesh m;
    for (int i = 0; i < around; ++i)
        for (int j = 0; j < n; ++j) {
            const float a = 6.2831853f * float(i) / float(around);
            m.points.push_back({profile[size_t(j)].x * std::sin(a), profile[size_t(j)].y, profile[size_t(j)].x * bodyDepth(profile[size_t(j)].y) * std::cos(a)});
        }
    const uint32_t top = uint32_t(m.points.size());
    m.points.push_back({0.0f, 0.1f, 0.0f});
    const uint32_t bottom = uint32_t(m.points.size());
    m.points.push_back({0.0f, profile.back().y, 0.0f});
    for (int i = 0; i < around; ++i) {
        const uint32_t a = uint32_t(i * n), b = uint32_t(((i + 1) % around) * n);
        for (uint32_t x : {top, a, b}) m.indices.push_back(x);
        for (int j = 0; j + 1 < n; ++j)
            for (uint32_t x : {a + uint32_t(j), a + uint32_t(j) + 1, b + uint32_t(j), b + uint32_t(j), a + uint32_t(j) + 1, b + uint32_t(j) + 1}) m.indices.push_back(x);
        for (uint32_t x : {a + uint32_t(n - 1), bottom, b + uint32_t(n - 1)}) m.indices.push_back(x);
    }
    jitterUlps(m.points, 2);
    return m;
}

// A sleeveless shirt as a tube 2 cm off the skin, from the neck to the hips.
khy::ClothMesh shirt(const glm::vec3& centre, int around, int rows) {
    khy::ClothMesh m;
    for (int j = 0; j < rows; ++j) {
        const float y = glm::mix(-0.13f, -0.72f, float(j) / float(rows - 1));
        const float r = bodyRadius(y) + 0.02f;
        for (int i = 0; i < around; ++i) {
            const float a = 6.2831853f * float(i) / float(around);
            m.positions.push_back(centre + glm::vec3(r * std::sin(a), y, (r * bodyDepth(y) + 0.008f) * std::cos(a)));
        }
    }
    for (int j = 0; j + 1 < rows; ++j)
        for (int i = 0; i < around; ++i) {
            const uint32_t a = uint32_t(j * around + i), b = uint32_t(j * around + (i + 1) % around), c = a + uint32_t(around), d = b + uint32_t(around);
            for (uint32_t x : {a, c, b, b, c, d}) m.indices.push_back(x);
        }
    jitterUlps(m.positions, 3);
    return m;
}

struct ShirtRun {
    double msMoving = 0.0, msStanding = 0.0, msLast = 0.0; // a step while the body moves, while it stands, in the last second
    int inside = 0;          // most shirt points inside the real body by more than 1 mm in one frame
    float deepest = 0.0f;     // deepest point in any frame, while the body moves too
    float deepestStanding = 0.0f; // the same once the body stands still
    float asleepAfter = -1.0f; // s after the body stopped
    size_t points = 0;
    float top = 0.0f; // its highest point at the end: still on the shoulders?
};

// way 0: ball, capsules for neck, shoulders and trunk; 1: the body's exact shape; 2: the same model as a triangle mesh.
ShirtRun shirtOnBody(const TriMesh& model, const khy::DistanceMap& truth, int way, int around, int rows, khy::ClothProtection protection, int standing) {
    khy::RigidWorld w(quiet());
    const glm::vec3 centre{0.0f, 1.62f, 0.0f}, hips{0.0f, 0.85f, 0.0f};
    struct Part {
        khy::RigidWorld::BodyId body;
        glm::vec3 at;
        glm::quat turn;
    };
    std::vector<Part> parts;
    const auto add = [&](khy::RigidWorld::BodyDesc b, const glm::vec3& at, const glm::quat& turn) {
        b.motion = khy::RigidWorld::Motion::Kinematic;
        b.clothOnly = true;
        b.position = centre + at;
        b.rotation = turn;
        parts.push_back({w.add(b), at, turn});
    };
    const glm::quat upright(1, 0, 0, 0);
    if (way == 0) {
        const auto capsule = [&](float radius, float half, const glm::vec3& at, const glm::quat& turn) {
            khy::RigidWorld::BodyDesc c;
            c.shape = khy::RigidWorld::Shape::Capsule;
            c.radius = radius;
            c.halfHeight = half;
            add(c, at, turn);
        };
        khy::RigidWorld::BodyDesc head;
        head.shape = khy::RigidWorld::Shape::Sphere;
        head.radius = 0.1f;
        add(head, glm::vec3(0.0f), upright);
        capsule(0.05f, 0.05f, {0.0f, -0.125f, 0.0f}, upright);
        capsule(0.07f, 0.13f, {0.0f, -0.24f, 0.0f}, glm::angleAxis(1.5708f, glm::vec3(0, 0, 1))); // shoulders
        capsule(0.1f, 0.2f, {0.08f, -0.52f, 0.0f}, upright);                                         // trunk, two side by side
        capsule(0.1f, 0.2f, {-0.08f, -0.52f, 0.0f}, upright);
    } else {
        khy::RigidWorld::BodyDesc exact = bodyOf(model, way == 1 ? khy::RigidWorld::Shape::DistanceMap : khy::RigidWorld::Shape::Mesh, centre);
        exact.mapCells = 64; // 1.4 cm cells on a body 0.9 m tall; at the default 32 the shirt creeps over 2.8 cm cells and takes 10 s to rest instead of 3.7
        add(exact, glm::vec3(0.0f), upright);
    }
    khy::ClothDesc c;
    c.mesh = shirt(centre, around, rows);
    c.fabric = khy::clothFabric("cotton");
    // 10 solver rounds, not the fabric's 6: at 6 a free garment carrying its own weight stretches (the collar went
    // from 0.46 to 1.05 m round and the shirt slid off the shoulders, on every kind of body); at 14 and more it
    // jitters on an exact body (section 47).
    c.fabric.iterations = 10;
    c.protection = protection;
    const auto cloth = w.addCloth(c);
    ShirtRun r;
    std::vector<glm::vec3> p;
    const int moving = 300;
    float t = 0.0f;
    glm::mat4 m(1.0f);
    for (int i = 0; i < moving + standing; ++i) {
        if (i < moving) { // twists and bends at the hips, eased in and out so it ends upright
            t += 1.0f / 60.0f;
            const float ease = std::sin(3.14159265f * float(i + 1) / float(moving));
            const glm::quat q = glm::angleAxis(0.8f * ease * std::sin(t * 2.5f), glm::vec3(0, 1, 0)) * glm::angleAxis(0.35f * ease * std::sin(t * 1.7f), glm::vec3(1, 0, 0));
            m = glm::translate(glm::mat4(1.0f), hips) * glm::mat4_cast(q) * glm::translate(glm::mat4(1.0f), -hips);
            for (const Part& part : parts) w.moveKinematic(part.body, glm::vec3(m * glm::vec4(centre + part.at, 1.0f)), q * part.turn, 1.0f / 60.0f);
        }
        const auto t0 = std::chrono::steady_clock::now();
        w.step(1.0f / 60.0f);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        (i < moving ? r.msMoving : r.msStanding) += ms / double(i < moving ? moving : standing);
        if (i >= moving + standing - 60) r.msLast += ms / 60.0;
        if (i >= moving && r.asleepAfter < 0.0f && w.clothStats(cloth).sleeping) r.asleepAfter = float(i - moving + 1) / 60.0f;
        w.clothPositions(cloth, p);
        if (i < 30) continue; // the shirt lands on the shoulders first
        r.points = p.size();
        r.top = -1e9f;
        for (const glm::vec3& v : p) r.top = std::max(r.top, v.y);
        const glm::mat4 back = glm::inverse(m * glm::translate(glm::mat4(1.0f), centre));
        int inside = 0;
        for (const glm::vec3& v : p) {
            float distance = 0.0f;
            if (!truth.sample(glm::vec3(back * glm::vec4(v, 1.0f)), distance) || distance >= -0.001f) continue;
            ++inside;
            r.deepest = std::max(r.deepest, -distance);
            if (i >= moving) r.deepestStanding = std::max(r.deepestStanding, -distance);
        }
        r.inside = std::max(r.inside, inside);
    }
    return r;
}

} // namespace

// A shirt on a body three ways. Holds what section 47 showed: on the real faces the shirt stays on the shoulders and
// out of the body, on a ball and capsules a tenth of it is inside the real body. KHY_SHIRT_TABLE=1 prints the section's
// table (both protections, the triangle mesh as the usual exact way, 15 s standing; about a minute).
TEST(DistanceMap, AShirtOnTheRealFacesOfABody) {
    const TriMesh model = body();
    ASSERT_TRUE(khy::DistanceMap::closed(model.indices));
    const khy::DistanceMap truth = khy::DistanceMap::bake(model.points, model.indices, 96);
    const ShirtRun usual = shirtOnBody(model, truth, 0, 48, 30, khy::ClothProtection::Basic, 60);
    const ShirtRun ours = shirtOnBody(model, truth, 1, 48, 30, khy::ClothProtection::Basic, 60);
    EXPECT_GT(ours.top, 1.62f - 0.25f) << "the shirt slid off the shoulders";
    EXPECT_LE(ours.inside, 3);
    std::printf("[distance map] shirt on the real faces: deepest %.2f mm (limit 15), standing still %.2f mm, inside %d, usual inside %d\n", double(ours.deepest) * 1000.0, double(ours.deepestStanding) * 1000.0, ours.inside, usual.inside);
    // A float step of noise in the shirt's and body's corners (KHY_TEST_ULP_SEED, what another libm's sin and cos do; G524) moved the deepest
    // point between 0 and 12.6 mm over 26 variants, 3 of them over the old 6 mm: the limit is the spread, not one tumble's number.
    EXPECT_LT(ours.deepest, 0.015f);
    // The depth is the body's own travel (hips twisting at up to about 0.6 m/s = 10 mm a frame, G536): once it stands still no point is inside.
    EXPECT_LT(ours.deepestStanding, 0.001f) << "the shirt stays in the body after it stopped moving (m)";
    EXPECT_GT(usual.inside, 50) << "the body no longer shows what a ball and capsules miss: the test proves nothing";
    if (!std::getenv("KHY_SHIRT_TABLE")) return;
    const char* names[3] = {"ball+capsules", "real faces", "triangle mesh"};
    for (khy::ClothProtection protection : {khy::ClothProtection::Basic, khy::ClothProtection::Full}) {
        std::printf("[shirt] 48 x 30 points, protection %s\n", protection == khy::ClothProtection::Full ? "full" : "basic");
        for (int way = 0; way < 3; ++way) {
            const ShirtRun r = shirtOnBody(model, truth, way, 48, 30, protection, 900);
            std::printf("[shirt]   %-14s moving %.3f ms, standing %.3f ms, last second %.3f ms, asleep after %.1f s, %d of %zu points inside, deepest %.1f mm\n", names[way], r.msMoving,
                        r.msStanding, r.msLast, double(r.asleepAfter), r.inside, r.points, double(r.deepest) * 1000.0);
        }
    }
}

// A dent pressed into the map in place (research/contact-theory.md, section 48): what a hit leaves in metal.
namespace {
// A steel plate 1 x 0.1 x 1 m round its middle, finely faced so the bake has work to do as on a real model.
TriMesh steelPlate() {
    TriMesh plate;
    const int n = 12;
    const auto corner = [&](int face, int i, int j) {
        const float u = float(i) / float(n) - 0.5f, v = float(j) / float(n) - 0.5f;
        switch (face) {
        case 0: return glm::vec3(u, 0.05f, v);
        case 1: return glm::vec3(u, -0.05f, -v);
        case 2: return glm::vec3(0.5f, 0.1f * u, v);
        case 3: return glm::vec3(-0.5f, 0.1f * u, -v);
        case 4: return glm::vec3(u, 0.1f * v, -0.5f);
        default: return glm::vec3(u, -0.1f * v, 0.5f);
        }
    };
    for (int face = 0; face < 6; ++face)
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) {
                const uint32_t base = uint32_t(plate.points.size());
                for (const glm::ivec2 c : {glm::ivec2{i, j}, {i + 1, j}, {i + 1, j + 1}, {i, j + 1}}) plate.points.push_back(corner(face, c.x, c.y));
                for (uint32_t k : {0u, 2u, 1u, 0u, 3u, 2u}) plate.indices.push_back(base + k);
            }
    // One corner per spot, so that every edge is shared by two faces (DistanceMap::closed).
    TriMesh welded;
    std::vector<uint32_t> to(plate.points.size());
    for (size_t i = 0; i < plate.points.size(); ++i) {
        size_t k = 0;
        while (k < welded.points.size() && glm::length(welded.points[k] - plate.points[i]) > 1e-5f) ++k;
        if (k == welded.points.size()) welded.points.push_back(plate.points[i]);
        to[i] = uint32_t(k);
    }
    for (uint32_t i : plate.indices) welded.indices.push_back(to[i]);
    return welded;
}
} // namespace

TEST(DistanceMap, ADentIsPressedIntoTheMapInPlace) {
    const TriMesh plate = steelPlate();
    ASSERT_TRUE(khy::DistanceMap::closed(plate.indices));
    for (int cells : {32, 64}) {
        auto t0 = std::chrono::steady_clock::now();
        khy::DistanceMap map = khy::DistanceMap::bake(plate.points, plate.indices, cells);
        const double bakeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        ASSERT_FALSE(map.empty());
        float before = 0.0f, far = 0.0f, after = 0.0f, farAfter = 0.0f, under = 0.0f;
        const glm::vec3 spot(0.1f, 0.03f, 0.05f), away(-0.35f, 0.0f, -0.3f), below(0.1f, -0.04f, 0.05f);
        ASSERT_TRUE(map.sample(spot, before));
        ASSERT_TRUE(map.sample(away, far));
        EXPECT_LT(before, -0.01f); // inside the plate, 2 cm under its top
        // A ball of 8 cm pressed 4 cm into the top.
        const glm::vec3 ball(0.1f, 0.09f, 0.05f);
        t0 = std::chrono::steady_clock::now();
        int changed = 0;
        const int rounds = 200;
        for (int k = 0; k < rounds; ++k) changed = std::max(changed, map.dent(ball, 0.08f)); // again finds nothing new, costs the same walk
        const double dentUs = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count() / double(rounds);
        EXPECT_GT(changed, 0);
        ASSERT_TRUE(map.sample(spot, after));
        ASSERT_TRUE(map.sample(away, farAfter));
        ASSERT_TRUE(map.sample(below, under));
        EXPECT_GT(after, 0.0f);                // the spot is in the dent now: outside
        EXPECT_NEAR(after, 0.08f - glm::length(spot - ball), 1.5f * map.cellSize());
        EXPECT_FLOAT_EQ(farAfter, far);        // the rest of the plate is untouched
        EXPECT_LT(under, 0.0f);                // 1 cm of steel is left under the dent
        EXPECT_EQ(map.dent(glm::vec3(0.0f, 0.5f, 0.0f), 0.05f), 0); // a ball that does not reach the plate changes nothing
        std::printf("[dent] %d cells a side: bake %.1f ms; the grid alone, one walk of the dent's cells %.1f us (%d cells changed). The whole call on a body is the line below\n", cells, bakeMs, dentUs, changed);
    }
}

// RigidWorld::dent: a small box and a cloth rest in the dent a hit left in a plate; before the dent they lie on its top.
TEST(DistanceMap, ThingsRestInADentPressedIntoABody) {
    const TriMesh model = steelPlate();
    float boxAt[2] = {0.0f, 0.0f}, clothAt[2] = {0.0f, 0.0f};
    for (int dented = 0; dented < 2; ++dented) {
        khy::RigidWorld w(quiet());
        khy::RigidWorld::BodyDesc g;
        g.shape = khy::RigidWorld::Shape::Box;
        g.motion = khy::RigidWorld::Motion::Static;
        g.halfExtents = glm::vec3(10.0f, 0.5f, 10.0f);
        g.position = glm::vec3(0.0f, -0.5f, 0.0f);
        w.add(g);
        khy::RigidWorld::BodyDesc d = bodyOf(model, khy::RigidWorld::Shape::DistanceMap, {0.0f, 0.05f, 0.0f});
        d.density = 7800.0f;
        d.mapCells = 64;
        d.mapPointSpacing = 0.02f; // its faces are 8 cm wide: without points on them a 4 cm box falls between its corners
        const auto plate = w.add(d);
        for (int i = 0; i < 30; ++i) w.step(1.0f / 60.0f);
        const float top = w.position(plate).y + 0.05f;
        EXPECT_FALSE(w.dent(plate, glm::vec3(0.0f, top + 0.5f, 0.0f), 0.05f)); // out of reach
        if (dented) {
            const auto t0 = std::chrono::steady_clock::now();
            ASSERT_TRUE(w.dent(plate, glm::vec3(0.2f, top + 0.04f, 0.1f), 0.08f));   // 4 cm deep, 14 cm wide
            std::printf("[dent] RigidWorld::dent on the body (map, surface points and their groups): %.0f us\n",
                        std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count());
            ASSERT_TRUE(w.dent(plate, glm::vec3(-0.2f, top + 0.04f, -0.1f), 0.08f)); // a second one for the cloth
        }
        khy::RigidWorld::BodyDesc b;
        b.halfExtents = glm::vec3(0.02f);
        b.position = glm::vec3(0.2f, top + 0.1f, 0.1f);
        const auto box = w.add(b);
        khy::ClothDesc c;
        c.mesh = khy::clothGrid({-0.2f, top + 0.08f, -0.1f}, 0.3f, 0.3f, 13, 13, {1, 0, 0}, {0, 0, 1});
        c.fabric = khy::clothFabric("silk");
        c.protection = khy::ClothProtection::Basic;
        const auto cloth = w.addCloth(c);
        for (int i = 0; i < 240; ++i) w.step(1.0f / 60.0f);
        boxAt[dented] = w.position(box).y - top;
        std::vector<glm::vec3> p;
        w.clothPositions(cloth, p);
        clothAt[dented] = p[p.size() / 2].y - top; // the sheet's middle
        EXPECT_NEAR(w.position(plate).y + 0.05f, top, 0.003f); // the plate itself lies as it lay
    }
    std::printf("[dent] above the plate's top: box %.1f mm before, %.1f mm in the dent; cloth middle %.1f mm before, %.1f mm in the dent\n", double(boxAt[0]) * 1000.0,
                double(boxAt[1]) * 1000.0, double(clothAt[0]) * 1000.0, double(clothAt[1]) * 1000.0);
    EXPECT_NEAR(boxAt[0], 0.02f, 0.005f);   // on the top
    EXPECT_NEAR(boxAt[1], -0.02f, 0.008f);  // on the dent's floor, 4 cm lower
    EXPECT_GT(clothAt[0], 0.0f);
    EXPECT_LT(clothAt[1], clothAt[0] - 0.01f); // the sheet's middle sags into the dent
}

// A ball dropped over a dent comes to rest in it. A capsule does not yet: it meets the plate's wrap (printed, not held).
TEST(DistanceMap, ABallAndACapsuleOverADent) {
    const TriMesh model = steelPlate();
    khy::RigidWorld w(quiet());
    khy::RigidWorld::BodyDesc g;
    g.shape = khy::RigidWorld::Shape::Box;
    g.motion = khy::RigidWorld::Motion::Static;
    g.halfExtents = glm::vec3(10.0f, 0.5f, 10.0f);
    g.position = glm::vec3(0.0f, -0.5f, 0.0f);
    w.add(g);
    khy::RigidWorld::BodyDesc d = bodyOf(model, khy::RigidWorld::Shape::DistanceMap, {0.0f, 0.05f, 0.0f});
    d.density = 7800.0f;
    d.mapCells = 64;
    d.mapPointSpacing = 0.02f;
    const auto plate = w.add(d);
    for (int i = 0; i < 30; ++i) w.step(1.0f / 60.0f);
    const float top = w.position(plate).y + 0.05f;
    ASSERT_TRUE(w.dent(plate, glm::vec3(0.2f, top + 0.04f, 0.1f), 0.08f));
    ASSERT_TRUE(w.dent(plate, glm::vec3(-0.2f, top + 0.04f, -0.1f), 0.08f));
    khy::RigidWorld::BodyDesc ball;
    ball.shape = khy::RigidWorld::Shape::Sphere;
    ball.radius = 0.03f;
    ball.position = glm::vec3(0.2f, top + 0.1f, 0.1f);
    const auto b = w.add(ball);
    khy::RigidWorld::BodyDesc cap;
    cap.shape = khy::RigidWorld::Shape::Capsule;
    cap.radius = 0.02f;
    cap.halfHeight = 0.02f;
    cap.rotation = glm::angleAxis(1.5708f, glm::vec3(0, 0, 1)); // lying
    cap.position = glm::vec3(-0.2f, top + 0.1f, -0.1f);
    const auto c = w.add(cap);
    for (int i = 0; i < 240; ++i) w.step(1.0f / 60.0f);
    std::printf("[dent] ball of 3 cm: middle %.1f mm above the old top (in the dent it would be -10, on the top 30); capsule of 2 cm: %.1f mm (in the dent -20, on the top 20)\n",
                double(w.position(b).y - top) * 1000.0, double(w.position(c).y - top) * 1000.0);
    EXPECT_NEAR(w.position(b).y - top, -0.01f, 0.005f); // 3 cm ball on the floor of a dent 4 cm deep
}

// ---- Hits on a limb that bends: one exact piece per bone ----------------------------------------------
namespace {

// A limb piece along +y from the joint at the origin: thick at the joint, thin at the far end, a muscle's belly on
// one side, flatter than it is wide. Not a capsule.
TriMesh limbPiece(float length, float thick, float thin, int around = 20, int rings = 24) {
    TriMesh m;
    for (int j = 0; j <= rings; ++j) {
        const float u = float(j) / float(rings);
        const float cap = std::sqrt(std::max(0.0f, 1.0f - std::pow(std::abs(2.0f * u - 1.0f), 6.0f))); // rounded ends
        const float r = glm::mix(thick, thin, u) * cap;
        for (int i = 0; i < around; ++i) {
            const float a = 6.2831853f * float(i) / float(around);
            const float belly = 1.0f + 0.35f * std::exp(-std::pow((u - 0.3f) / 0.18f, 2.0f)) * std::max(0.0f, std::cos(a)); // on +x
            m.points.push_back({r * belly * std::cos(a), u * length, 0.75f * r * std::sin(a)});
        }
    }
    for (int j = 0; j < rings; ++j)
        for (int i = 0; i < around; ++i) {
            const uint32_t a = uint32_t(j * around + i), b = uint32_t(j * around + (i + 1) % around), c = a + uint32_t(around), d = b + uint32_t(around);
            for (uint32_t x : {a, c, b, b, c, d}) m.indices.push_back(x);
        }
    return m;
}

float rayOnTriangles(const TriMesh& m, const glm::mat4& placed, const glm::vec3& from, const glm::vec3& dir) {
    float best = -1.0f;
    for (size_t k = 0; k + 2 < m.indices.size(); k += 3) {
        const glm::vec3 a = glm::vec3(placed * glm::vec4(m.points[m.indices[k]], 1.0f));
        const glm::vec3 e1 = glm::vec3(placed * glm::vec4(m.points[m.indices[k + 1]], 1.0f)) - a, e2 = glm::vec3(placed * glm::vec4(m.points[m.indices[k + 2]], 1.0f)) - a;
        const glm::vec3 p = glm::cross(dir, e2);
        const float det = glm::dot(e1, p);
        if (std::abs(det) < 1e-12f) continue;
        const glm::vec3 t = from - a;
        const float u = glm::dot(t, p) / det;
        if (u < 0.0f || u > 1.0f) continue;
        const glm::vec3 q = glm::cross(t, e1);
        const float v = glm::dot(dir, q) / det;
        if (v < 0.0f || u + v > 1.0f) continue;
        const float d = glm::dot(e2, q) / det;
        if (d > 0.0f && (best < 0.0f || d < best)) best = d;
    }
    return best;
}

} // namespace

// An arm of two bones that bends at the elbow. Each bone carries its own piece of the model as an exact shape, moved
// with the bone, exactly as a game moves hit boxes. The same strikes are judged on a capsule a bone (the usual hit
// boxes) and on the pieces, in three poses, against the triangles themselves.
TEST(DistanceMap, HitsOnALimbThatBendsOnePiecePerBone) {
    const TriMesh upper = limbPiece(0.30f, 0.055f, 0.045f), fore = limbPiece(0.27f, 0.045f, 0.03f);
    int landed[2] = {0, 0}, onSkin[2] = {0, 0}, air[2] = {0, 0}, through[2] = {0, 0};
    float worst[2] = {0.0f, 0.0f};
    for (int exact = 0; exact < 2; ++exact) {
        khy::RigidWorld world(quiet());
        khy::RigidWorld::BodyId bones[2];
        for (int b = 0; b < 2; ++b) {
            const TriMesh& piece = b == 0 ? upper : fore;
            khy::RigidWorld::BodyDesc d = bodyOf(piece, exact ? khy::RigidWorld::Shape::DistanceMap : khy::RigidWorld::Shape::Capsule, glm::vec3(0.0f));
            d.motion = khy::RigidWorld::Motion::Kinematic;
            d.mapCells = 48;
            if (!exact) { // a capsule round the bone, as thick as the piece in the middle; its own middle is the bone's middle
                d.points.clear();
                d.indices.clear();
                d.radius = b == 0 ? 0.05f : 0.0375f;
                d.halfHeight = (b == 0 ? 0.30f : 0.27f) * 0.5f - d.radius;
            }
            bones[b] = world.add(d);
            ASSERT_NE(bones[b], khy::RigidWorld::kNoBody);
        }
        uint32_t rng = 0x00c0ffeeu;
        const auto random01 = [&rng] {
            rng = rng * 1664525u + 1013904223u;
            return float(rng >> 8) / float(1u << 24);
        };
        for (float bend : {0.0f, 0.8f, 1.6f}) {
            // The shoulder at (0, 1.4, 0), the upper arm hanging and swung forward a little, the elbow bent by `bend`.
            const glm::quat q0 = glm::angleAxis(glm::pi<float>() - 0.3f, glm::vec3(1, 0, 0));
            const glm::vec3 shoulder(0.0f, 1.4f, 0.0f);
            const glm::vec3 elbow = shoulder + q0 * glm::vec3(0.0f, 0.30f, 0.0f);
            const glm::quat q1 = q0 * glm::angleAxis(-bend, glm::vec3(1, 0, 0));
            const glm::mat4 placed[2] = {glm::translate(glm::mat4(1.0f), shoulder) * glm::mat4_cast(q0), glm::translate(glm::mat4(1.0f), elbow) * glm::mat4_cast(q1)};
            for (int b = 0; b < 2; ++b) {
                const glm::quat q = b == 0 ? q0 : q1;
                const glm::vec3 joint = b == 0 ? shoulder : elbow;
                // The exact piece's own zero is the joint; a capsule's is the bone's middle.
                world.setTransform(bones[b], exact ? joint : joint + q * glm::vec3(0.0f, (b == 0 ? 0.30f : 0.27f) * 0.5f, 0.0f), q);
            }
            world.step(1.0f / 60.0f);
            const glm::vec3 middle = (shoulder + elbow + q1 * glm::vec3(0.0f, 0.27f, 0.0f)) * 0.5f;
            for (int i = 0; i < 1500; ++i) {
                const float a = 6.2831853f * random01(), h = 2.0f * random01() - 1.0f, s = std::sqrt(1.0f - h * h);
                const glm::vec3 from = middle + glm::vec3(s * std::cos(a), h, s * std::sin(a)) * 1.0f;
                const glm::vec3 to = middle + glm::vec3(random01() - 0.5f, random01() - 0.5f, random01() - 0.5f) * 0.5f;
                const glm::vec3 dir = glm::normalize(to - from);
                const float t0 = rayOnTriangles(upper, placed[0], from, dir), t1 = rayOnTriangles(fore, placed[1], from, dir);
                const float truth = t0 < 0.0f ? t1 : t1 < 0.0f ? t0 : std::min(t0, t1);
                const khy::RigidWorld::RayHit hit = world.raycast(from, dir, 2.0f);
                if (truth < 0.0f) {
                    if (hit.hit) ++air[exact];
                    continue;
                }
                ++landed[exact];
                if (!hit.hit) {
                    ++through[exact];
                    continue;
                }
                const float away = std::abs(hit.distance - truth);
                worst[exact] = std::max(worst[exact], away);
                if (away <= 0.005f) ++onSkin[exact];
            }
        }
    }
    for (int exact = 0; exact < 2; ++exact)
        std::printf("[limb] %-22s of %d strikes that should land: %d on the skin (within 5 mm), worst %.1f cm off, %d went through, %d hit thin air\n",
                    exact ? "a piece per bone" : "a capsule per bone", landed[exact], onSkin[exact], double(worst[exact]) * 100.0, through[exact], air[exact]);
    EXPECT_EQ(landed[0], landed[1]);
    EXPECT_GT(onSkin[1], landed[1] * 95 / 100); // the pieces put a blow on the skin, in every pose
    EXPECT_LT(air[1], landed[1] / 50);
    EXPECT_GT(onSkin[1], onSkin[0]);
}

// Two rings that START inside each other (report section 25, limit 2): one stands through the other's tube. However
// they start, they must come apart and not stay hooked for good.
TEST(DistanceMapBodies, RingsThatStartInsideEachOtherComeApart) {
    const TriMesh r = ring(0.18f, 0.06f);
    const khy::DistanceMap map = khy::DistanceMap::bake(r.points, r.indices, 32, 0.03f);
    const std::vector<glm::vec3> feel = khy::DistanceMap::shellPoints(r.points, r.indices, 0.02f);
    struct Start {
        const char* name;
        glm::vec3 offset; // the second ring's middle from the first one's
        float tilt;       // radians it is turned about x (0: both flat, 1.57: it stands)
    };
    // The tube is 6 cm thick: (0.18, 0, 0) puts the standing ring's middle on the lying ring's tube line.
    const Start starts[] = { { "standing, its tube through the other's tube, dead centre", { 0.0f, 0.18f, 0.0f }, 1.5708f },
                             { "standing, tubes crossing 2 cm off centre", { 0.0f, 0.16f, 0.02f }, 1.5708f },
                             { "standing, tubes crossing 4 cm off centre", { 0.01f, 0.14f, 0.0f }, 1.5708f },
                             { "both flat, shifted a third of a ring", { 0.12f, 0.0f, 0.0f }, 0.0f },
                             { "both flat, one 3 cm above, shifted", { 0.2f, 0.03f, 0.05f }, 0.0f },
                             { "tilted 45 degrees through the tube", { 0.05f, 0.1f, 0.0f }, 0.785f } };
    for (const bool gravity : { false, true }) {
        for (const Start& st : starts) {
            khy::RigidWorld::Settings s = quiet();
            s.maxBodies = 65536;
            s.stepsPerFrame = 2;
            s.overlapAllowed = 0.001f;
            if (!gravity) s.gravity = glm::vec3(0.0f);
            khy::RigidWorld world(s);
            floorOf(world);
            khy::RigidWorld::BodyDesc a = bodyOf(r, khy::RigidWorld::Shape::DistanceMap, { 0.0f, 0.5f, 0.0f });
            a.shareKey = "ring";
            a.mapPointSpacing = 0.02f;
            khy::RigidWorld::BodyDesc b = a;
            b.position = a.position + st.offset;
            b.rotation = glm::angleAxis(st.tilt, glm::vec3(1.0f, 0.0f, 0.0f));
            const auto ia = world.add(a), ib = world.add(b);
            auto deep = [&]() {
                return std::max(khy::DistanceMap::deepestInside(feel, world.transform(ia), map, world.transform(ib)),
                                khy::DistanceMap::deepestInside(feel, world.transform(ib), map, world.transform(ia)));
            };
            const float before = deep();
            float freeAt = -1.0f, fastest = 0.0f;
            for (int i = 0; i < 300; ++i) {
                world.step(1.0f / 60.0f);
                if (freeAt < 0.0f && deep() < 0.005f) freeAt = float(i + 1) / 60.0f;
                fastest = std::max({ fastest, glm::length(world.velocity(ia)), glm::length(world.velocity(ib)) });
            }
            const float after = deep();
            std::printf("[hooked start] %-8s %-58s %5.1f mm inside at the start, %5.1f mm after 5 s, fastest %.1f m/s%s\n", gravity ? "gravity" : "floating", st.name,
                        double(before * 1000.0f), double(after * 1000.0f), double(fastest), freeAt >= 0.0f ? (", first free after " + khy::floatText(double(freeAt)).substr(0, 4) + " s").c_str() : ", never free");
            EXPECT_LT(after, 0.01f) << st.name << (gravity ? " (gravity)" : " (floating)");
        }
    }
}

// G815 (SHAPE-1): a map of a mesh that is not closed. A Synty crate has no underside: the rays counted its middle outside (a map of
// "nothing in here"); filled from the outside, shut by the floor it stands on, its middle is deep inside. Two boxes pushed through
// each other: the rays crossed two faces in the overlap and called it outside; the fill counts it in.
TEST(DistanceMap, AnOpenCrateAndTwoBoxesPushedThroughEachOtherHaveAnInside) {
    auto box = [](TriMesh& m, glm::vec3 lo, glm::vec3 hi, int skip) {
        const uint32_t base = uint32_t(m.points.size());
        for (int k = 0; k < 8; ++k) m.points.push_back({(k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z});
        static const uint32_t f[6][6] = {{0, 4, 2, 2, 4, 6}, {1, 3, 5, 3, 7, 5}, {0, 1, 4, 1, 5, 4},
                                         {2, 6, 3, 3, 6, 7}, {0, 2, 1, 1, 2, 3}, {4, 5, 6, 5, 7, 6}};
        for (int s = 0; s < 6; ++s)
            if (s != skip)
                for (uint32_t v : f[s]) m.indices.push_back(base + v);
    };
    TriMesh crate;
    box(crate, {-0.5f, 0.0f, -0.5f}, {0.5f, 1.0f, 0.5f}, /*no underside*/ 2);
    ASSERT_FALSE(khy::DistanceMap::closed(crate.indices));
    const khy::DistanceMap c = khy::DistanceMap::bake(crate.points, crate.indices, 32);
    float d = 0.0f;
    ASSERT_TRUE(c.sample(glm::vec3(0.0f, 0.5f, 0.0f), d));
    EXPECT_LT(d, -0.4f) << "half a metre in from every side";
    ASSERT_TRUE(c.sample(glm::vec3(0.0f, 1.02f, 0.0f), d));
    EXPECT_GT(d, 0.0f) << "just over its lid";
    EXPECT_NEAR(d, 0.02f, 0.03f);

    TriMesh two;
    box(two, {-1.0f, 0.0f, -0.25f}, {0.25f, 0.5f, 0.25f}, -1);
    box(two, {-0.25f, 0.0f, -0.25f}, {1.0f, 0.5f, 0.25f}, -1);
    ASSERT_TRUE(khy::DistanceMap::closed(two.indices));
    const khy::DistanceMap t = khy::DistanceMap::bake(two.points, two.indices, 48);
    ASSERT_TRUE(t.sample(glm::vec3(0.0f, 0.25f, 0.0f), d));
    EXPECT_LT(d, -0.15f) << "the overlap is inside both";
    ASSERT_TRUE(t.sample(glm::vec3(0.6f, 0.25f, 0.0f), d));
    EXPECT_LT(d, -0.15f);
}
