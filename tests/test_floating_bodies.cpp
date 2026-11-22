#include "kke/FloatingBodies.h"
#include "kke/Steps.h"
#include "kke/Ocean.h"
#include "kke/OceanRenderer.h"

#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <cmath>
#include <algorithm>
#include <cstdint>
#include <vector>

namespace {
// Calm water: no waves, surface at y = 0.
kke::OceanWaves calm() {
    kke::OceanWaves o;
    o.waves().clear();
    return o;
}
float simulate(kke::FloatingBodies& fb, const kke::OceanWaves& o, float seconds) {
    const int frames = static_cast<int>(std::ceil(seconds * 60.0f));
    for (int i = 0; i < frames; ++i) fb.step(1.0f / 60.0f, o, static_cast<float>(i) / 60.0f);
    return static_cast<float>(frames) / 60.0f;
}
} // namespace

TEST(Ocean, CalmWaterIsFlatAndWavesStayBounded) {
    kke::OceanWaves o = calm();
    EXPECT_FLOAT_EQ(o.height({ 3.0f, -2.0f }, 1.0f), 0.0f);
    kke::OceanWaves w;
    w.setWind(8.0f, 0.4f);
    float maxAmp = 0.0f;
    for (const auto& wave : w.waves()) maxAmp += wave.amplitude;
    for (const float x : kke::stepsBelow<float>(-20, 20, 1.3f)) {
        float h = w.height({ x, x * 0.3f }, 2.0f);
        EXPECT_LE(std::fabs(h), maxAmp + 1e-3f);
        EXPECT_GT(w.normal({ x, 0.0f }, 2.0f).y, 0.3f);
    }
}

TEST(Ocean, HeightMatchesDisplacedSurface) {
    // height(x) must land on the same surface displacement() draws.
    kke::OceanWaves w;
    w.setWind(8.0f, 0.4f);
    glm::vec2 p(4.0f, -1.5f);
    glm::vec3 d = w.displacement(p, 3.0f);
    EXPECT_NEAR(w.height({ p.x + d.x, p.y + d.z }, 3.0f), d.y, 0.02f);
}

TEST(FloatingBodies, DensityDecidesFloatOrSink) {
    kke::OceanWaves o = calm();
    kke::FloatingBodies fb;
    size_t wood = fb.add(glm::vec3(0.5f), 500.0f, { 0, 1, 0 });
    size_t ice = fb.add(glm::vec3(0.5f), 917.0f, { 5, 1, 0 });
    size_t iron = fb.add(glm::vec3(0.3f), 7800.0f, { 10, 1, 0 });
    simulate(fb, o, 15.0f);
    // Wood (500/1025) floats about half submerged: centre near +0.01 m.
    EXPECT_NEAR(fb.bodies()[wood].position.y, 0.5f - 1.0f * 500.0f / 1025.0f, 0.12f);
    // Ice floats with ~10% above water.
    EXPECT_NEAR(fb.bodies()[ice].position.y, 0.5f - 1.0f * 917.0f / 1025.0f, 0.12f);
    // Iron rests on the sea floor.
    EXPECT_NEAR(fb.bodies()[iron].position.y, fb.seaFloorY + 0.3f, 0.05f);
}

TEST(FloatingBodies, TiltedBoxRightsItself) {
    kke::OceanWaves o = calm();
    kke::FloatingBodies fb;
    // A flat raft (wide, low) starts tilted 30 degrees.
    size_t raft = fb.add(glm::vec3(1.0f, 0.15f, 0.6f), 400.0f, { 0, 0, 0 }, glm::angleAxis(0.52f, glm::vec3(0, 0, 1)));
    simulate(fb, o, 12.0f);
    glm::vec3 up = glm::mat3_cast(fb.bodies()[raft].orientation) * glm::vec3(0, 1, 0);
    EXPECT_GT(up.y, 0.97f);
}

TEST(FloatingBodies, WavesMoveFloatingThings) {
    kke::OceanWaves w;
    w.setWind(8.0f, 0.0f);
    kke::FloatingBodies fb;
    size_t crate = fb.add(glm::vec3(0.4f), 500.0f, { 0, 0.2f, 0 });
    float minY = 1e9f, maxY = -1e9f;
    for (const float t : kke::stepsBelow<float>(0.0f, 12.0f, 1.0f / 60.0f)) {
        fb.step(1.0f / 60.0f, w, t);
        if (t > 4.0f) { minY = std::min(minY, fb.bodies()[crate].position.y); maxY = std::max(maxY, fb.bodies()[crate].position.y); }
    }
    EXPECT_GT(maxY - minY, 0.2f);                  // it bobs with the swell
    EXPECT_TRUE(std::isfinite(fb.bodies()[crate].position.x));
}

TEST(FloatingBodies, LongFlatHullStaysUpright) {
    // The sea demo's boat: long, wide and low, light (hull + air). A narrow
    // sample grid (5x2x4) once tipped it over (point height bug).
    kke::OceanWaves o = calm();
    kke::FloatingBodies fb;
    size_t boat = fb.add(glm::vec3(1.6f, 0.35f, 0.6f), 280.0f, { 0, 0.2f, 0 });
    simulate(fb, o, 10.0f);
    glm::vec3 up = glm::mat3_cast(fb.bodies()[boat].orientation) * glm::vec3(0, 1, 0);
    EXPECT_GT(up.y, 0.99f);
    EXPECT_NEAR(fb.bodies()[boat].position.y, 0.35f - 0.7f * 280.0f / 1025.0f, 0.06f);
}

TEST(FloatingBodies, BallastedBoatRidesSwellWithoutCapsizing) {
    // The sea demo's boat in its default 7 m/s wind swell for 20 s. Without
    // heave damping it was launched 2.7 m off a crest and capsized; without
    // a low centre of mass it heeled ~50 degrees.
    kke::OceanWaves w;
    w.setWind(7.0f, 0.4f, 0.6f);
    kke::FloatingBodies fb;
    size_t boat = fb.add(glm::vec3(1.6f, 0.35f, 0.6f), 280.0f, { 0, 0.2f, 0 });
    fb.bodies()[boat].linearDrag = 0.8f;
    fb.bodies()[boat].centerOfMassOffset = glm::vec3(0.0f, -0.3f, 0.0f);
    float minUp = 1.0f, maxY = -1e9f;
    for (const float t : kke::stepsBelow<float>(0.0f, 20.0f, 1.0f / 60.0f)) {
        fb.step(1.0f / 60.0f, w, t);
        minUp = std::min(minUp, (glm::mat3_cast(fb.bodies()[boat].orientation) * glm::vec3(0, 1, 0)).y);
        maxY = std::max(maxY, fb.bodies()[boat].position.y);
    }
    EXPECT_GT(minUp, 0.8f);   // never heels past ~37 degrees
    EXPECT_LT(maxY, 2.0f);    // never launched far above the crests (sum of amplitudes ~1.6 m)
}

TEST(FloatingBodies, LongHullsSailSideBySideWithoutBouncing) {
    // Two 30 m ships 5 m apart, beam to beam (3 m wide each): bounding
    // spheres (12 m each) would shove them 19 m apart; capsules leave them be.
    kke::OceanWaves o = calm();
    kke::FloatingBodies fb;
    size_t a = fb.add(glm::vec3(15.0f, 1.5f, 1.5f), 300.0f, { 0, 0, 0 });
    size_t b = fb.add(glm::vec3(15.0f, 1.5f, 1.5f), 300.0f, { 0, 0, 5.0f });
    simulate(fb, o, 3.0f);
    EXPECT_NEAR(fb.bodies()[b].position.z - fb.bodies()[a].position.z, 5.0f, 0.2f);
}

TEST(FloatingBodies, OverlappingHullsArePushedApart) {
    kke::OceanWaves o = calm();
    kke::FloatingBodies fb;
    size_t a = fb.add(glm::vec3(15.0f, 1.5f, 1.5f), 300.0f, { 0, 0, 0 });
    size_t b = fb.add(glm::vec3(15.0f, 1.5f, 1.5f), 300.0f, { 10.0f, 0, 1.0f });
    simulate(fb, o, 1.0f);
    EXPECT_GT(std::abs(fb.bodies()[b].position.z - fb.bodies()[a].position.z), 2.9f); // a beam apart
}

TEST(FloatingBodies, RemovedSlotsAreReused) {
    kke::FloatingBodies fb;
    size_t a = fb.add(glm::vec3(0.5f), 500.0f, { 0, 0, 0 });
    size_t b = fb.add(glm::vec3(0.5f), 500.0f, { 3, 0, 0 });
    fb.remove(a);
    EXPECT_EQ(fb.aliveCount(), 1u);
    EXPECT_EQ(fb.add(glm::vec3(0.5f), 500.0f, { 6, 0, 0 }), a);
    EXPECT_EQ(fb.bodies().size(), 2u);
    EXPECT_TRUE(fb.bodies()[b].alive);
}

// The sea stays out of a hull (kke::WaterMask, ocean.frag's insideHull): inside its
// footprint between keel and rail, turned and moved with the ship; the tapered bow
// leaves the sea beside it; outside, above the rail and under the keel the sea stays.
TEST(OceanMask, TheSeaStaysOutOfTheHullOnly) {
    kke::WaterMask m;
    m.position = glm::vec3(10.0f, 0.0f, 5.0f);
    m.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 1, 0)); // bow (+Z) turned to +X
    m.halfBeam = 2.0f;
    m.halfLength = 6.0f;
    m.bottom = -1.0f;
    m.top = 1.5f;
    m.roundness = 4.0f;
    m.bowTaper = 0.8f;
    EXPECT_TRUE(kke::OceanRenderer::masked(m, glm::vec3(10.0f, 0.5f, 5.0f)));   // amidships
    EXPECT_TRUE(kke::OceanRenderer::masked(m, glm::vec3(14.0f, 0.0f, 5.0f)));   // toward the bow (+X now)
    EXPECT_FALSE(kke::OceanRenderer::masked(m, glm::vec3(10.0f, 0.5f, 9.0f)));  // beside it
    EXPECT_FALSE(kke::OceanRenderer::masked(m, glm::vec3(10.0f, 2.0f, 5.0f)));  // over the rail
    EXPECT_FALSE(kke::OceanRenderer::masked(m, glm::vec3(10.0f, -2.0f, 5.0f))); // under the keel
    EXPECT_FALSE(kke::OceanRenderer::masked(m, glm::vec3(14.5f, 0.0f, 6.5f)));  // beside the narrow bow
    EXPECT_TRUE(kke::OceanRenderer::masked(m, glm::vec3(6.0f, 0.0f, 6.5f)));    // the square stern there is still hull
}

namespace {
// A test hull, ship space: a square transom at z = -3, a bow narrowing from z = 1 to a
// point at z = 3, sides up to the rail at y = 1, a V bottom whose keel rises from
// y = -1 amidships to y = 0 at the ends.
float testBeam(float z) { return z <= 1.0f ? 1.5f : 1.5f - 1.45f * (z - 1.0f) / 2.0f; }
float testKeel(float z) { return -1.0f + (z / 3.0f) * (z / 3.0f); }
bool insideTestHull(const glm::vec3& p, float grow) {
    if (p.z < -3.0f - grow || p.z > 3.0f + grow || p.y > 1.0f + grow) return false;
    const float z = std::clamp(p.z, -3.0f, 3.0f), w = testBeam(z), k = testKeel(z), mid = k + 0.5f * (1.0f - k);
    if (p.y < k - grow) return false;
    const float half = p.y >= mid ? w : w * std::max(p.y - k, 0.0f) / (mid - k);
    return std::abs(p.x) < half + grow;
}
void testHullMesh(std::vector<glm::vec3>& pos, std::vector<uint32_t>& idx) {
    const int stations = 121;
    for (int i = 0; i < stations; ++i) {
        const float z = -3.0f + 6.0f * float(i) / float(stations - 1), w = testBeam(z), k = testKeel(z), mid = k + 0.5f * (1.0f - k);
        for (const glm::vec2 q : { glm::vec2(-w, 1.0f), glm::vec2(-w, mid), glm::vec2(0.0f, k), glm::vec2(w, mid), glm::vec2(w, 1.0f) })
            pos.emplace_back(q.x, q.y, z);
    }
    for (int i = 0; i + 1 < stations; ++i)
        for (uint32_t c = 0; c < 4; ++c) {
            const uint32_t a = uint32_t(i) * 5 + c, b = a + 5;
            idx.insert(idx.end(), { a, b, a + 1, a + 1, b, b + 1 });
        }
}
} // namespace

// The mask measured from a hull's mesh: the sea is left out inside it and nowhere else,
// not behind a square stern, nor under a keel that rises toward the ends (where a box
// from keel to rail would open a hole in the sea).
TEST(OceanMask, AHullsOwnShapeLeavesNoHoleInTheSea) {
    std::vector<glm::vec3> pos;
    std::vector<uint32_t> idx;
    testHullMesh(pos, idx);
    kke::WaterMask m;
    m.shape = kke::HullShape::fromTriangles(pos, idx, 1.0f);
    ASSERT_TRUE(m.shape.valid());
    m.position = glm::vec3(10.0f, 0.0f, 5.0f);
    m.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0, 1, 0)); // bow (+Z) turned to +X
    auto world = [&](glm::vec3 local) { return m.position + m.rotation * local; };
    EXPECT_TRUE(kke::OceanRenderer::masked(m, world({ 0.0f, 0.0f, 0.0f })));     // amidships at the waterline
    EXPECT_TRUE(kke::OceanRenderer::masked(m, world({ 1.2f, 0.3f, -2.0f })));    // near the side, aft
    EXPECT_TRUE(kke::OceanRenderer::masked(m, world({ 0.05f, 0.5f, 2.5f })));    // in the narrow bow
    EXPECT_FALSE(kke::OceanRenderer::masked(m, world({ 1.7f, 0.0f, 0.0f })));    // beside it
    EXPECT_FALSE(kke::OceanRenderer::masked(m, world({ 0.0f, 1.2f, 0.0f })));    // over the rail
    EXPECT_FALSE(kke::OceanRenderer::masked(m, world({ 0.0f, -1.1f, 0.0f })));   // under the keel
    EXPECT_FALSE(kke::OceanRenderer::masked(m, world({ 0.0f, -0.4f, -2.8f })));  // under the keel where it rises aft
    EXPECT_FALSE(kke::OceanRenderer::masked(m, world({ 0.5f, 0.0f, -3.2f })));   // behind the transom
    EXPECT_FALSE(kke::OceanRenderer::masked(m, world({ 0.5f, 0.5f, 2.8f })));    // beside the bow's point
    // Everywhere: never left out outside the hull (no hole), and nearly all of its inside is.
    int inside = 0, covered = 0;
    for (const float z : kke::steps<float>(-3.5f, 3.5f, 0.07f))
        for (const float y : kke::steps<float>(-1.3f, 1.3f, 0.05f))
            for (const float x : kke::steps<float>(-1.8f, 1.8f, 0.06f)) {
                const glm::vec3 p(x, y, z);
                const bool masked = kke::OceanRenderer::masked(m, world(p));
                if (masked) {
                    EXPECT_TRUE(insideTestHull(p, 0.01f)) << "a hole in the sea at " << x << ", " << y << ", " << z;
                }
                if (insideTestHull(p, -0.25f)) {
                    ++inside;
                    covered += masked ? 1 : 0;
                }
            }
    ASSERT_GT(inside, 1000);
    EXPECT_GT(float(covered) / float(inside), 0.9f);
}
