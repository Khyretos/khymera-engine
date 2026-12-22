#include "khy/Index.h"
#include "khy/MpmWater.h"
#include "khy/TaskPool.h"
#include "SameBits.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <stdexcept>
#include <utility>
#include <vector>

namespace {

// A small tank: 0.6 x 0.8 x 0.3 m, 5 cm cells.
khy::MpmWater::Params tank() {
    khy::MpmWater::Params p;
    p.boundsMin = glm::vec3(0.0f);
    p.boundsMax = glm::vec3(0.6f, 0.8f, 0.3f);
    p.cellSize = 0.05f;
    return p;
}

void run(khy::MpmWater& w, float seconds, float dt = 1.0f / 60.0f) {
    for (int i = 0; i < int(std::lround(seconds / dt)); ++i) w.step(dt);
}

// Height of the water's surface: the mean of the top particle in each
// column of the tank's floor plan.
float surfaceHeight(const khy::MpmWater& w, float cell) {
    const glm::vec3 lo = w.params().boundsMin, hi = w.params().boundsMax;
    const int nx = int((hi.x - lo.x) / cell), nz = int((hi.z - lo.z) / cell);
    std::vector<float> top(size_t(nx * nz), -1.0f);
    for (const glm::vec3& x : w.positions()) {
        const int i = std::clamp(int((x.x - lo.x) / cell), 0, nx - 1), k = std::clamp(int((x.z - lo.z) / cell), 0, nz - 1);
        top[khy::toIndex(k * nx + i)] = std::max(top[khy::toIndex(k * nx + i)], x.y);
    }
    float sum = 0.0f;
    int count = 0;
    for (float t : top)
        if (t >= 0.0f) {
            sum += t;
            ++count;
        }
    return count ? sum / float(count) : 0.0f;
}

bool sameState(const khy::MpmWater& a, const khy::MpmWater& b) {
    using khy::test::sameBits;
    return sameBits(a.positions(), b.positions()) && sameBits(a.velocities(), b.velocities()) && sameBits(a.volumes(), b.volumes());
}

// A body the test moves itself (no rigid-body engine): gravity plus what
// the water did, standing on the tank's floor.
void moveBody(khy::MpmWater::Body& b, const glm::vec3& gravity, float dt) {
    b.velocity += b.deltaVelocity + gravity * dt;
    b.position += b.velocity * dt;
    if (b.position.y < b.halfExtents.y) {
        b.position.y = b.halfExtents.y;
        b.velocity.y = std::max(b.velocity.y, 0.0f);
        b.velocity.x *= 0.9f;
        b.velocity.z *= 0.9f;
    }
}

} // namespace

TEST(MpmWater, ADamBreakSettlesKeepingItsWaterAndVolume) {
    khy::MpmWater w(tank());
    const size_t n = w.fill(glm::vec3(0.0f), glm::vec3(0.3f, 0.4f, 0.3f));
    EXPECT_EQ(n, size_t(12 * 16 * 12));
    run(w, 7.0f);
    ASSERT_EQ(w.size(), n);
    for (const glm::vec3& x : w.positions()) {
        ASSERT_TRUE(std::isfinite(x.x) && std::isfinite(x.y) && std::isfinite(x.z));
        ASSERT_GE(x.x, 0.0f);
        ASSERT_LE(x.x, 0.6f);
        ASSERT_GE(x.y, 0.0f);
        ASSERT_LE(x.z, 0.3f);
    }
    // Calming down (APIC keeps the slosh going a while; nothing flies
    // off), spread over the whole floor: 0.3 x 0.4 m of water over 0.6 m
    // is 0.2 m deep (a little less: weakly compressible, and the top
    // particles sit a quarter cell under the surface).
    float meanSpeed = 0.0f;
    for (const glm::vec3& v : w.velocities()) meanSpeed += glm::length(v);
    meanSpeed /= float(w.size());
    EXPECT_LT(meanSpeed, 0.15f);
    EXPECT_LT(w.stats().maxSpeed, 0.5f);
    const float h = surfaceHeight(w, 0.05f);
    EXPECT_GT(h, 0.16f);
    EXPECT_LT(h, 0.22f);
    // Squeezed by its own weight, a few percent at most.
    float mean = 0.0f;
    for (float j : w.volumes()) mean += j;
    mean /= float(w.size());
    EXPECT_GT(mean, 0.95f);
    EXPECT_LT(mean, 1.02f);
}

TEST(MpmWater, SameResultOnAnyNumberOfThreads) {
    auto make = [] {
        auto w = std::make_unique<khy::MpmWater>(tank());
        w->fill(glm::vec3(0.0f), glm::vec3(0.3f, 0.5f, 0.3f));
        khy::MpmWater::Body box;
        box.position = glm::vec3(0.45f, 0.3f, 0.15f);
        box.halfExtents = glm::vec3(0.06f);
        box.mass = 1.0f;
        w->bodies().push_back(box);
        return w;
    };
    auto one = make(), four = make();
    khy::TaskPool pool1(1), pool4(4);
    one->setTaskPool(&pool1);
    four->setTaskPool(&pool4);
    for (int i = 0; i < 40; ++i) {
        one->step(1.0f / 60.0f);
        four->step(1.0f / 60.0f);
        moveBody(one->bodies()[0], one->params().gravity, 1.0f / 60.0f);
        moveBody(four->bodies()[0], four->params().gravity, 1.0f / 60.0f);
    }
    EXPECT_TRUE(sameState(*one, *four));
    EXPECT_TRUE(khy::test::sameBits(one->bodies()[0].position, four->bodies()[0].position));
}

TEST(MpmWater, ALightBoxFloatsAndAHeavyOneSinks) {
    for (float density : { 400.0f, 3000.0f }) {
        khy::MpmWater w(tank());
        w.fill(glm::vec3(0.0f), glm::vec3(0.6f, 0.3f, 0.3f));
        khy::MpmWater::Body box;
        box.halfExtents = glm::vec3(0.08f);
        box.position = glm::vec3(0.3f, 0.45f, 0.15f); // dropped from above the water
        box.mass = density * 0.16f * 0.16f * 0.16f;
        w.bodies().push_back(box);
        const float dt = 1.0f / 60.0f;
        for (int i = 0; i < 300; ++i) {
            w.step(dt);
            moveBody(w.bodies()[0], w.params().gravity, dt);
        }
        const khy::MpmWater::Body& b = w.bodies()[0];
        const float level = surfaceHeight(w, 0.05f);
        if (density < 1000.0f) {
            // Floating: 40% of it under the surface (a little more or less
            // with the coarse grid), and nearly still.
            const float under = (level - (b.position.y - b.halfExtents.y)) / (2.0f * b.halfExtents.y);
            EXPECT_GT(under, 0.15f) << "level " << level << ", box at " << b.position.y;
            EXPECT_LT(under, 0.75f) << "level " << level << ", box at " << b.position.y;
            EXPECT_LT(std::fabs(b.velocity.y), 0.15f);
        } else {
            EXPECT_LT(b.position.y, b.halfExtents.y + 0.02f) << "a heavy box sinks to the floor";
        }
    }
}

TEST(MpmWater, AStreamPushesABodyAlong) {
    khy::MpmWater::Params p = tank();
    p.gravity = glm::vec3(0.0f);
    khy::MpmWater w(p);
    w.fill(glm::vec3(0.0f, 0.3f, 0.05f), glm::vec3(0.2f, 0.5f, 0.25f), glm::vec3(2.0f, 0.0f, 0.0f));
    khy::MpmWater::Body box;
    box.position = glm::vec3(0.4f, 0.4f, 0.15f);
    box.halfExtents = glm::vec3(0.05f);
    box.mass = 0.5f;
    w.bodies().push_back(box);
    float pushed = 0.0f;
    for (int i = 0; i < 20; ++i) {
        w.step(1.0f / 60.0f);
        pushed += w.bodies()[0].deltaVelocity.x;
    }
    EXPECT_GT(pushed, 0.3f);
    // A body the water can't move (mass 0) gets nothing, and stops it.
    khy::MpmWater wall(p);
    wall.fill(glm::vec3(0.0f, 0.3f, 0.05f), glm::vec3(0.2f, 0.5f, 0.25f), glm::vec3(2.0f, 0.0f, 0.0f));
    box.mass = 0.0f;
    box.halfExtents = glm::vec3(0.05f, 0.5f, 0.3f);
    wall.bodies().push_back(box);
    run(wall, 0.5f);
    EXPECT_EQ(wall.bodies()[0].deltaVelocity, glm::vec3(0.0f));
    for (const glm::vec3& x : wall.positions()) ASSERT_LT(x.x, 0.4f - 0.05f + 1e-4f);
}

TEST(MpmWater, RemoveIfAndClear) {
    khy::MpmWater w(tank());
    w.fill(glm::vec3(0.0f), glm::vec3(0.2f, 0.2f, 0.2f));
    const size_t n = w.size();
    w.removeIf([&](size_t i) { return w.positions()[i].x < 0.1f; });
    EXPECT_LT(w.size(), n);
    EXPECT_GT(w.size(), 0u);
    for (const glm::vec3& x : w.positions()) EXPECT_GE(x.x, 0.1f);
    w.step(1.0f / 60.0f);
    w.clear();
    EXPECT_EQ(w.size(), 0u);
    w.step(1.0f / 60.0f); // nothing to do, nothing breaks
}

TEST(MpmWater, ATankTooBigForTheGridBudgetIsRefused) {
    khy::MpmWater::Params p;
    p.boundsMin = glm::vec3(-50.0f);
    p.boundsMax = glm::vec3(50.0f);
    p.cellSize = 0.05f;
    EXPECT_THROW(khy::MpmWater w(p), std::invalid_argument);
}


// The water's speed against an experiment: Martin and Moyce (1952) let a
// square column of water (a x a) collapse along a channel and timed the
// surge front. In their units, T = t sqrt(2g/a) and Z = front / a, the
// front reaches Z ~ 2.6 at T = 2 and Z ~ 3.9 at T = 3 (water slows it a
// little against the shallow-water theory's 2 sqrt(g a)). Goo would lag
// far behind; a too-springy fluid would run ahead.
TEST(MpmWater, ADamBreakFrontRunsAsFastAsRealWater) {
    khy::MpmWater::Params p;
    const float a = 0.3f;
    p.boundsMin = glm::vec3(0.0f);
    p.boundsMax = glm::vec3(1.6f, 0.6f, 0.1f);
    p.cellSize = 0.025f;
    khy::MpmWater w(p);
    w.fill(glm::vec3(0.0f), glm::vec3(a, a, 0.1f));
    const float dt = 1.0f / 120.0f, scale = std::sqrt(2.0f * 9.81f / a);
    auto front = [&] {
        std::vector<float> xs;
        for (const glm::vec3& x : w.positions()) xs.push_back(x.x);
        std::sort(xs.begin(), xs.end());
        return xs[size_t(float(xs.size()) * 0.998f)] / a; // the front, not one stray drop
    };
    float t = 0.0f;
    auto runTo = [&](float T) {
        while (t * scale < T) {
            w.step(dt);
            t += dt;
        }
    };
    runTo(2.0f);
    const float z2 = front();
    runTo(3.0f);
    const float z3 = front();
    EXPECT_GT(z2, 2.2f);
    EXPECT_LT(z2, 3.0f);
    EXPECT_GT(z3, 3.4f);
    EXPECT_LT(z3, 4.4f);
}

// What made the ice scene's water look like goo: a wave in a hand-deep
// pool (the scene's 12 cm) lasts only as long as the grid resolves it. The
// grid smooths everything under about three cells, so at 5 cm cells a
// slosh across a 1.2 m channel is mostly gone after two swings, where real
// water (viscosity 1e-6 m^2/s) would barely have lost any. At 3.5 cm cells
// (water_demo's default on a GPU) it keeps going about as long as at 2.5.
namespace {
// The slosh's size (left end's mean height minus the right end's, doubled)
// at its start and its largest over 4.0 .. 4.8 s (two swings on).
std::pair<float, float> sloshOf(float cell) {
    khy::MpmWater::Params p;
    p.boundsMin = glm::vec3(0.0f);
    p.boundsMax = glm::vec3(1.2f, 0.6f, 0.1f);
    p.cellSize = cell;
    p.soundSpeed = 24.0f;
    p.tension = 0.0f;
    khy::MpmWater w(p);
    w.fill(glm::vec3(0.0f), glm::vec3(0.6f, 0.16f, 0.1f)); // 16 cm on the left, 8 on the right: 12 on average
    w.fill(glm::vec3(0.6f, 0.0f, 0.0f), glm::vec3(1.2f, 0.08f, 0.1f));
    auto slosh = [&] {
        double l = 0.0, r = 0.0;
        int nl = 0, nr = 0;
        for (const glm::vec3& x : w.positions()) {
            if (x.x < 0.3f) {
                l += double(x.y);
                ++nl;
            } else if (x.x > 0.9f) {
                r += double(x.y);
                ++nr;
            }
        }
        return float(2.0 * (l / nl - r / nr));
    };
    const float start = slosh();
    float later = 0.0f;
    for (int i = 1; i <= 576; ++i) { // 4.8 s at 120 Hz
        w.step(1.0f / 120.0f);
        if (i >= 480) later = std::max(later, std::fabs(slosh()));
    }
    return { start, later };
}
} // namespace

TEST(MpmWaterWaves, AWaveInAShallowPoolKeepsRunning) {
    const auto [start5, later5] = sloshOf(0.05f);
    const auto [start35, later35] = sloshOf(0.035f);
    EXPECT_GT(start35, 0.06f);
    EXPECT_GT(later35, 0.33f * start35) << "3.5 cm cells keep the wave going";
    EXPECT_LT(later5 / start5, 0.85f * later35 / start35) << "5 cm cells smooth it away faster";
}

namespace {

khy::MpmWater::Params coldTank() {
    khy::MpmWater::Params p = tank();
    p.thermal = true;
    p.ambientTemperature = -10.0f;
    return p;
}

glm::vec3 extentOf(const khy::MpmWater& w, bool solidOnly) {
    glm::vec3 lo(1e9f), hi(-1e9f);
    for (size_t i = 0; i < w.size(); ++i) {
        if (solidOnly && !w.solids()[i]) continue;
        lo = glm::min(lo, w.positions()[i]);
        hi = glm::max(hi, w.positions()[i]);
    }
    return hi - lo;
}

float enthalpy(const khy::MpmWater& w) { // temperature plus latent heat taken in, summed
    double sum = 0.0;
    for (size_t i = 0; i < w.size(); ++i) sum += static_cast<double>(w.temperatures()[i] + w.params().latentHeat * w.meltFractions()[i]);
    return float(sum / double(w.size()));
}

} // namespace

// Without Params::thermal nothing is solid, whatever a spawn says.
TEST(MpmWater, SolidsNeedThermal) {
    khy::MpmWater w(tank());
    w.fill(glm::vec3(0.1f), glm::vec3(0.3f), glm::vec3(0.0f), khy::MpmWater::Spawn{ -10.0f, true });
    EXPECT_GT(w.size(), 0u);
    EXPECT_EQ(w.solidCount(), 0u);
}

// An ice slab in freezing air falls, lands (it may tip over: it stands on
// its narrow side) and stays the same slab.
TEST(MpmWater, AnIceCubeKeepsItsShape) {
    khy::MpmWater w(coldTank());
    const size_t n = w.fill(glm::vec3(0.2f, 0.3f, 0.1f), glm::vec3(0.4f, 0.5f, 0.2f), glm::vec3(0.0f), khy::MpmWater::Spawn{ -10.0f, true });
    ASSERT_EQ(w.solidCount(), n);
    const std::vector<glm::vec3> start = w.positions();
    run(w, 2.0f);
    EXPECT_EQ(w.solidCount(), n);
    // The same slab: distances between its particles kept (it may have
    // turned over, so boxes around it don't tell).
    double change = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const size_t j = (i * 37 + 11) % n;
        const float d0 = glm::length(start[i] - start[j]);
        if (d0 > 0.02f) change += static_cast<double>(std::fabs(glm::length(w.positions()[i] - w.positions()[j]) - d0) / d0);
    }
    EXPECT_LT(change / double(n), 0.08);
    float lowest = 1.0f;
    for (const glm::vec3& x : w.positions()) lowest = std::min(lowest, x.y);
    EXPECT_LT(lowest, 1.5f * coldTank().cellSize); // it fell 30 cm to the floor; the grid stops it up to about a cell above (clang 5.3 cm, gcc below 5)
    for (const glm::vec3& x : w.positions()) ASSERT_TRUE(std::isfinite(x.x) && std::isfinite(x.y) && std::isfinite(x.z));
}

// The same amount of water as liquid spreads over the floor instead.
TEST(MpmWater, TheSameWaterLiquidSpreads) {
    khy::MpmWater::Params p = coldTank();
    p.ambientTemperature = 20.0f;
    khy::MpmWater w(p);
    w.fill(glm::vec3(0.2f, 0.3f, 0.1f), glm::vec3(0.4f, 0.5f, 0.2f), glm::vec3(0.0f), khy::MpmWater::Spawn{ 20.0f, false });
    run(w, 2.0f);
    EXPECT_EQ(w.solidCount(), 0u);
    EXPECT_GT(extentOf(w, false).x, 0.5f);
}

// Ice dropped in warm water melts, the water cools, and the heat adds up:
// what the water lost went into the ice (warming it, then melting it).
TEST(MpmWater, IceMeltsInWarmWaterAndCoolsIt) {
    khy::MpmWater::Params p = coldTank();
    khy::MpmWater w(p);
    const size_t water = w.fill(glm::vec3(0.0f), glm::vec3(0.6f, 0.15f, 0.3f), glm::vec3(0.0f), khy::MpmWater::Spawn{ 40.0f, false });
    const size_t ice = w.fill(glm::vec3(0.2f, 0.3f, 0.1f), glm::vec3(0.35f, 0.45f, 0.2f), glm::vec3(0.0f), khy::MpmWater::Spawn{ -5.0f, true });
    ASSERT_GE(ice, 80u);
    const float h0 = enthalpy(w);
    auto meanOf = [&](const std::vector<float>& v, size_t from, size_t to) {
        double sum = 0.0;
        for (size_t i = from; i < to; ++i) sum += static_cast<double>(v[i]);
        return float(sum / double(to - from));
    };
    run(w, 1.0f);
    EXPECT_GT(meanOf(w.temperatures(), water, water + ice), -5.0f); // warming
    run(w, 7.0f);
    EXPECT_LT(w.solidCount(), ice * 8 / 10); // melting, from where the water touches it
    EXPECT_GT(meanOf(w.meltFractions(), water, water + ice), 0.3f);
    EXPECT_LT(meanOf(w.temperatures(), 0, water), 39.0f); // the water paid for it
    EXPECT_NEAR(enthalpy(w), h0, 0.03f * std::fabs(h0) + 0.3f);
}

// A freezer zone sets a pool solid in the shape it had; tipped over
// (gravity sideways) the slab stays a slab, where water would pour.
TEST(MpmWater, WaterFreezesInTheShapeItHas) {
    khy::MpmWater::Params p = coldTank();
    p.ambientTemperature = 5.0f;
    khy::MpmWater w(p);
    const size_t n = w.fill(glm::vec3(0.0f), glm::vec3(0.6f, 0.1f, 0.3f), glm::vec3(0.0f), khy::MpmWater::Spawn{ 5.0f, false });
    w.heatZones().push_back(khy::MpmHeatZone{ glm::vec3(-1.0f), glm::vec3(2.0f), -30.0f, 3.0f });
    run(w, 3.0f);
    EXPECT_EQ(w.solidCount(), n);
    for (float t : w.temperatures()) EXPECT_LT(t, 0.0f);
    const float wide = extentOf(w, true).x;
    w.heatZones().clear();
    w.setAmbient(-30.0f, 1.0f);
    w.setGravity(glm::vec3(9.81f, -1.0f, 0.0f)); // the tank tipped onto its side
    run(w, 1.5f);
    EXPECT_EQ(w.solidCount(), n);
    EXPECT_GT(extentOf(w, true).x, 0.85f * wide);
}

// fillMesh fills a closed mesh's inside and nothing else: a cube gets a
// cube's worth, and a ring has nothing in its hole.
TEST(MpmWater, FillMeshFillsTheInsideOnly) {
    khy::MpmWater::Params p = coldTank();
    khy::MpmWater w(p);
    const std::vector<glm::vec3> v = { { -1, -1, -1 }, { 1, -1, -1 }, { 1, 1, -1 }, { -1, 1, -1 }, { -1, -1, 1 }, { 1, -1, 1 }, { 1, 1, 1 }, { -1, 1, 1 } };
    const std::vector<uint32_t> cube = { 0, 2, 1, 0, 3, 2, 4, 5, 6, 4, 6, 7, 0, 1, 5, 0, 5, 4, 2, 3, 7, 2, 7, 6, 0, 4, 7, 0, 7, 3, 1, 2, 6, 1, 6, 5 };
    const glm::mat4 place = glm::scale(glm::translate(glm::mat4(1.0f), glm::vec3(0.3f, 0.3f, 0.15f)), glm::vec3(0.1f));
    const size_t n = w.fillMesh(v, cube, place, khy::MpmWater::Spawn{ -5.0f, true });
    const float expected = std::pow(0.2f / 0.025f, 3.0f); // half-cell spacing over a 0.2 m cube
    EXPECT_NEAR(float(n), expected, 0.2f * expected);
    EXPECT_EQ(w.solidCount(), n);

    // A square ring: four boxes round a hole, as one mesh.
    khy::MpmWater r(p);
    std::vector<glm::vec3> rv;
    std::vector<uint32_t> ri;
    const glm::vec3 centres[4] = { { -0.1f, 0, 0 }, { 0.1f, 0, 0 }, { 0, 0, -0.1f }, { 0, 0, 0.1f } };
    const glm::vec3 halves[4] = { { 0.03f, 0.05f, 0.13f }, { 0.03f, 0.05f, 0.13f }, { 0.07f, 0.05f, 0.03f }, { 0.07f, 0.05f, 0.03f } };
    for (int b = 0; b < 4; ++b) {
        const uint32_t base = uint32_t(rv.size());
        for (const glm::vec3& c : v) rv.push_back(centres[b] + c * halves[b]);
        for (uint32_t i : cube) ri.push_back(base + i);
    }
    const glm::mat4 at = glm::translate(glm::mat4(1.0f), glm::vec3(0.3f, 0.2f, 0.15f));
    ASSERT_GT(r.fillMesh(rv, ri, at), 0u);
    for (const glm::vec3& x : r.positions()) {
        const glm::vec3 d = x - glm::vec3(0.3f, 0.2f, 0.15f);
        EXPECT_FALSE(std::fabs(d.x) < 0.06f && std::fabs(d.z) < 0.06f) << "a particle in the hole";
    }
}

// Melting and freezing give the same result on any thread count too.
TEST(MpmWater, MeltingIsTheSameOnAnyNumberOfThreads) {
    auto make = [] {
        khy::MpmWater::Params p = coldTank();
        auto w = std::make_unique<khy::MpmWater>(p);
        w->fill(glm::vec3(0.0f), glm::vec3(0.6f, 0.1f, 0.3f), glm::vec3(0.0f), khy::MpmWater::Spawn{ 60.0f, false });
        w->fill(glm::vec3(0.2f, 0.2f, 0.1f), glm::vec3(0.35f, 0.35f, 0.2f), glm::vec3(0.0f), khy::MpmWater::Spawn{ -20.0f, true });
        w->heatZones().push_back(khy::MpmHeatZone{ glm::vec3(0.0f), glm::vec3(0.1f, 0.8f, 0.3f), -40.0f, 5.0f });
        return w;
    };
    auto one = make(), four = make();
    khy::TaskPool pool1(1), pool4(4);
    one->setTaskPool(&pool1);
    four->setTaskPool(&pool4);
    for (int i = 0; i < 60; ++i) {
        one->step(1.0f / 60.0f);
        four->step(1.0f / 60.0f);
    }
    EXPECT_TRUE(sameState(*one, *four));
    EXPECT_TRUE(khy::test::sameBits(one->temperatures(), four->temperatures()));
    EXPECT_EQ(one->solids(), four->solids());
}

// Task 124: a broken particle (NaN position, or NaN or infinite velocity,
// from the game) used to index outside the grid: int(floor(NaN)) is a
// huge negative node, a write anywhere in memory (on the GPU the same
// bug class froze an AMD driver). Now it comes back to rest at the wall,
// nothing else in the water turns NaN, and a body in it stays sane.
TEST(MpmWater, ABrokenParticleNeverLeavesTheGridOrSpreads) {
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    for (bool thermal : { false, true }) {
        khy::MpmWater::Params p = tank();
        p.thermal = thermal;
        khy::MpmWater w(p);
        w.fill(glm::vec3(0.0f), glm::vec3(0.6f, 0.3f, 0.3f));
        const size_t sane = w.size();
        w.add(glm::vec3(nan, 0.1f, 0.1f));
        w.add(glm::vec3(nan));
        w.add(glm::vec3(0.3f, 0.1f, 0.15f), glm::vec3(nan, 0.0f, 0.0f));
        w.add(glm::vec3(0.2f, 0.2f, 0.1f), glm::vec3(0.0f, -inf, 0.0f));
        khy::MpmWater::Body box;
        box.halfExtents = glm::vec3(0.06f);
        box.position = glm::vec3(0.3f, 0.35f, 0.15f);
        box.mass = 400.0f * 0.12f * 0.12f * 0.12f;
        w.bodies().push_back(box);
        const float dt = 1.0f / 60.0f;
        for (int i = 0; i < 30; ++i) {
            w.step(dt);
            moveBody(w.bodies()[0], w.params().gravity, dt);
        }
        ASSERT_EQ(w.size(), sane + 4);
        const glm::vec3 lo = p.boundsMin, hi = p.boundsMax;
        for (size_t i = 0; i < w.size(); ++i) {
            const glm::vec3 x = w.positions()[i], v = w.velocities()[i];
            ASSERT_TRUE(std::isfinite(x.x) && std::isfinite(x.y) && std::isfinite(x.z)) << "particle " << i << " thermal " << thermal;
            ASSERT_TRUE(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z)) << "particle " << i << " thermal " << thermal;
            ASSERT_TRUE(std::isfinite(w.volumes()[i])) << "particle " << i;
            EXPECT_TRUE(x.x >= lo.x && x.y >= lo.y && x.z >= lo.z && x.x <= hi.x && x.y <= hi.y && x.z <= hi.z) << "particle " << i;
            if (thermal) {
                EXPECT_TRUE(std::isfinite(w.temperatures()[i])) << "particle " << i;
            }
        }
        const khy::MpmWater::Body& b = w.bodies()[0];
        EXPECT_TRUE(std::isfinite(b.position.y) && std::isfinite(b.velocity.y) && std::isfinite(b.deltaVelocity.y));
        EXPECT_GT(b.position.y, 0.0f);
    }
}

namespace {
// Every particle's position, velocity, volume (and temperature) is a
// number, and the position is inside the tank.
::testing::AssertionResult allSane(const khy::MpmWater& w) {
    const glm::vec3 lo = w.params().boundsMin, hi = w.params().boundsMax;
    for (size_t i = 0; i < w.size(); ++i) {
        const glm::vec3 x = w.positions()[i], v = w.velocities()[i];
        if (!(std::isfinite(x.x) && std::isfinite(x.y) && std::isfinite(x.z)) || !(std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z)) ||
            !std::isfinite(w.volumes()[i]) || (w.params().thermal && !std::isfinite(w.temperatures()[i])))
            return ::testing::AssertionFailure() << "particle " << i << " is not a number";
        if (!(x.x >= lo.x && x.y >= lo.y && x.z >= lo.z && x.x <= hi.x && x.y <= hi.y && x.z <= hi.z))
            return ::testing::AssertionFailure() << "particle " << i << " left the tank";
    }
    return ::testing::AssertionSuccess();
}
} // namespace

// Task 124b: the guard tests a block of 64 particles at once. A broken
// particle first in the water, in the middle and last, on 1 and 4
// threads (the blocks then start at each task's first particle), is still
// caught, after every step, and the water on 4 threads is the same.
TEST(MpmWater, ABrokenParticleInABlockOfSaneOnesIsStillCaught) {
    const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
    for (bool thermal : { false, true }) {
        auto make = [&] {
            khy::MpmWater::Params p = tank();
            p.thermal = thermal;
            auto w = std::make_unique<khy::MpmWater>(p);
            w->add(glm::vec3(nan, 0.1f, 0.1f));
            w->fill(glm::vec3(0.0f), glm::vec3(0.3f, 0.3f, 0.3f));
            w->add(glm::vec3(0.2f, 0.2f, 0.1f), glm::vec3(0.0f, inf, 0.0f));
            if (thermal) w->add(glm::vec3(0.25f, 0.1f, 0.1f), glm::vec3(0.0f), khy::MpmWater::Spawn{ nan, false });
            w->fill(glm::vec3(0.3f, 0.0f, 0.0f), glm::vec3(0.6f, 0.3f, 0.3f));
            w->add(glm::vec3(0.3f, 0.1f, 0.15f), glm::vec3(nan, 0.0f, 0.0f));
            return w;
        };
        auto one = make(), four = make();
        ASSERT_GT(one->size(), 4u * 512u) << "enough particles for several tasks of several blocks";
        khy::TaskPool pool1(1), pool4(4);
        one->setTaskPool(&pool1);
        four->setTaskPool(&pool4);
        for (int i = 0; i < 20; ++i) {
            one->step(1.0f / 60.0f);
            four->step(1.0f / 60.0f);
            ASSERT_TRUE(allSane(*one)) << "step " << i << " thermal " << thermal;
            ASSERT_TRUE(allSane(*four)) << "step " << i << " thermal " << thermal;
        }
        EXPECT_TRUE(sameState(*one, *four));
    }
}

// Task 124b: later liquid substeps of a step skip the particle test and
// trust G2P's output. A body the game hands as NaN turns every grid node
// NaN: G2P then puts the particles to rest, and the NaN-safe wall clamp
// puts the one its push turned NaN back on the wall, so the water stays a
// number inside the tank after every step (the body itself is the game's).
TEST(MpmWater, ANaNBodyNeverTurnsTheWaterNaN) {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (bool thermal : { false, true }) {
        khy::MpmWater::Params p = tank();
        p.thermal = thermal;
        khy::MpmWater w(p);
        w.fill(glm::vec3(0.0f), glm::vec3(0.6f, 0.3f, 0.3f));
        khy::MpmWater::Body box;
        box.halfExtents = glm::vec3(0.06f);
        box.position = glm::vec3(0.3f, 0.2f, 0.15f);
        box.mass = 10.0f;
        w.bodies().push_back(box);
        for (int i = 0; i < 20; ++i) {
            w.bodies()[0].position = i % 4 == 1 ? glm::vec3(nan, 0.2f, 0.15f) : box.position;
            w.bodies()[0].velocity = i % 4 == 3 ? glm::vec3(0.0f, nan, 0.0f) : glm::vec3(0.0f);
            w.step(1.0f / 60.0f);
            ASSERT_TRUE(allSane(w)) << "step " << i << " thermal " << thermal;
        }
    }
}

// Task 124b: G2P tests its particles only when a grid node is not sane.
// Particles the game gives an absurd but finite speed (3e38 m/s: a number,
// so a NaN test alone lets them in) make nodes that big, so those substeps
// take the guarded path (the only test that does: sane water never), and
// nothing turns NaN or leaves the tank at any step's end.
TEST(MpmWater, AnAbsurdSpeedIsCaughtOnTheGrid) {
    for (bool thermal : { false, true }) {
        khy::MpmWater::Params p = tank();
        p.thermal = thermal;
        khy::MpmWater w(p);
        w.fill(glm::vec3(0.0f), glm::vec3(0.6f, 0.3f, 0.3f));
        for (int i = 0; i < 8; ++i) {
            const float s = (i & 1) ? 3e38f : -3e38f;
            w.add(glm::vec3(0.05f + 0.07f * float(i), 0.1f + 0.02f * float(i % 3), 0.07f + 0.02f * float(i % 4)), glm::vec3(s, -s, (i & 2) ? s : -s));
        }
        for (int i = 0; i < 20; ++i) {
            w.step(1.0f / 60.0f);
            ASSERT_TRUE(allSane(w)) << "step " << i << " thermal " << thermal;
        }
    }
}

