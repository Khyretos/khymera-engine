// Things that bend when hit and stand still otherwise (khy/WakeBodies.h, row 29c step 2): a hit wakes a wall into its
// cage, the dent stays where it landed, it settles and bakes the dent into its still mesh, the budget wakes it on its
// coarser cage or refuses it, a dent past the break depth breaks it, and with bake off it only rests.
#include "khy/WakeBodies.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace {

// A box from `lo` to `hi`, each face its own four corners (as tests/test_vehicle_cage.cpp's shell).
khy::ModelData box(const glm::vec3& lo, const glm::vec3& hi) {
    const glm::vec3 c[8] = { { 0, 0, 0 }, { 1, 0, 0 }, { 1, 1, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 0, 1 }, { 1, 1, 1 }, { 0, 1, 1 } };
    const int faces[6][4] = { { 4, 5, 6, 7 }, { 1, 0, 3, 2 }, { 5, 1, 2, 6 }, { 0, 4, 7, 3 }, { 3, 7, 6, 2 }, { 0, 1, 5, 4 } };
    khy::ModelData m;
    m.meshes.resize(1);
    m.meshes[0].name = "SM_Wall";
    for (const auto& f : faces) {
        auto at = [&](int k) { return lo + c[f[k]] * (hi - lo); };
        const glm::vec3 n = glm::normalize(glm::cross(at(1) - at(0), at(3) - at(0)));
        const uint32_t first = static_cast<uint32_t>(m.meshes[0].vertices.size());
        for (int k = 0; k < 4; ++k) {
            khy::ModelVertex v;
            v.position = at(k);
            v.normal = n;
            m.meshes[0].vertices.push_back(v);
        }
        m.meshes[0].indices.insert(m.meshes[0].indices.end(), { first, first + 1, first + 2, first, first + 2, first + 3 });
    }
    m.boundsMin = lo;
    m.boundsMax = hi;
    return m;
}

// A wall 2 m wide, 1.2 m high, 0.3 m thick, its front face at z = +0.15, standing at (5, 0, 3).
const khy::ModelData& wall() {
    static const khy::ModelData m = box(glm::vec3(-1.0f, 0.0f, -0.15f), glm::vec3(1.0f, 1.2f, 0.15f));
    return m;
}
const glm::mat4 kPlace = glm::translate(glm::mat4(1.0f), glm::vec3(5.0f, 0.0f, 3.0f));
const glm::vec3 kHit(5.0f, 0.8f, 3.15f);  // the middle of its front face, world
const glm::vec3 kPush(0.0f, 0.0f, -1.0f); // into it
const glm::vec3 kEye(5.0f, 1.6f, 8.0f);

khy::WakeBodyOptions springs() {
    khy::WakeBodyOptions o;
    o.solver = "springs";
    return o;
}

// The deepest a drawn corner of the front face near the hit is pushed in (m, from z = 0.15 in the model).
float dentIn(const std::vector<std::vector<khy::ModelVertex>>& rest) {
    float deepest = 0.0f;
    for (const auto& part : rest)
        for (const khy::ModelVertex& v : part)
            if (std::abs(v.position.x) < 0.4f && std::abs(v.position.y - 0.8f) < 0.4f && v.position.z > 0.0f)
                deepest = std::max(deepest, 0.15f - v.position.z);
    return deepest;
}

// Steps until it is still (Static or Resting) or `seconds` pass; true when it got there.
bool settle(khy::WakeBodies& b, uint32_t id, float seconds) {
    for (int i = 0; i < static_cast<int>(seconds * 60.0f); ++i) {
        b.update(1.0f / 60.0f);
        if (b.zones().state(id) != khy::WakeZones::State::Awake) return true;
    }
    return false;
}

} // namespace

TEST(WakeBodies, AHitWakesItTheDentStaysAndIsBakedInWhenItSettles) {
    khy::WakeBodies bodies(springs());
    const uint32_t id = bodies.add(7, wall(), kPlace, 1.0f, "wall");
    ASSERT_NE(id, 0u);
    const khy::WakeBodies::Body* b = bodies.body(id);
    ASSERT_TRUE(b);
    EXPECT_EQ(b->instance, 7u);
    EXPECT_NEAR(b->lo.x, 4.0f, 1e-4f);
    EXPECT_NEAR(b->hi.z, 3.15f, 1e-4f);
    EXPECT_GT(b->cage.tets.tets.size(), b->coarseCage.tets.tets.size()) << "the coarser cage has fewer tets";
    EXPECT_EQ(bodies.zones().state(id), khy::WakeZones::State::Static) << "it stands still until hit";
    EXPECT_TRUE(bodies.update(1.0f / 60.0f).empty()) << "nothing to step while nothing is awake";
    EXPECT_EQ(bodies.hit(glm::vec3(0.0f, 0.8f, 0.0f), kPush, 0.1f, kEye).zone, 0u) << "a hit in nothing wakes nothing";

    const khy::WakeBodies::Hit h = bodies.hit(kHit, kPush, 0.1f, kEye);
    EXPECT_EQ(h.zone, id);
    EXPECT_TRUE(h.woke);
    EXPECT_FALSE(h.coarse);
    EXPECT_EQ(bodies.zones().state(id), khy::WakeZones::State::Awake);
    EXPECT_GT(bodies.zones().awakeTets(), 0u);
    ASSERT_TRUE(settle(bodies, id, 6.0f)) << "it never settled";
    b = bodies.body(id);
    EXPECT_EQ(bodies.zones().state(id), khy::WakeZones::State::Static) << "settled, it sleeps again";
    EXPECT_EQ(bodies.zones().awakeTets(), 0u) << "its tets are freed";
    EXPECT_FALSE(b->solver) << "baked: no solver kept";
    EXPECT_EQ(b->bakes, 1u);
    EXPECT_TRUE(b->topology) << "the still mesh changed: draw its new topology";
    EXPECT_TRUE(bodies.takeTopology(id));
    EXPECT_FALSE(bodies.takeTopology(id)) << "told once";
    const float dent = dentIn(b->dented.rest);
    EXPECT_GT(dent, 0.02f) << "the dent is baked into the still mesh";
    EXPECT_LT(dent, 0.2f);
    // The dent is where it was hit: the back bulges behind it (a 30 cm thing bends through, as a car's shell does), never
    // further than the front went in, and away from the hit the back and the ends stay where they were.
    float bulge = 0.0f, farBack = 0.0f, ends = 0.0f;
    for (const auto& part : b->dented.rest)
        for (const khy::ModelVertex& v : part) {
            if (v.position.z < -0.149f) {
                bulge = std::max(bulge, -0.15f - v.position.z);
                if (std::abs(v.position.x) > 0.8f) farBack = std::max(farBack, std::abs(v.position.z + 0.15f));
            }
            if (std::abs(v.position.x) > 0.99f) ends = std::max(ends, std::abs(std::abs(v.position.x) - 1.0f));
        }
    EXPECT_LE(bulge, dent + 0.005f) << "the back went further than the front: dent " << dent << " m, back " << bulge << " m";
    EXPECT_LT(farBack, 0.02f) << "the back moved away from the hit";
    EXPECT_LT(ends, 0.02f) << "an end moved";
    // A second hit bends on from the baked shape.
    EXPECT_TRUE(bodies.hit(kHit, kPush, 0.05f, kEye).woke);
    ASSERT_TRUE(settle(bodies, id, 6.0f));
    EXPECT_GE(dentIn(bodies.body(id)->dented.rest), dent - 1e-3f) << "the baked dent stays under the new one";
    EXPECT_EQ(bodies.body(id)->wakes, 2u);
}

TEST(WakeBodies, OverTheBudgetItWakesOnItsCoarserCageOrIsRefused) {
    khy::WakeBodyOptions o = springs();
    khy::WakeBodies probe(o);
    const uint32_t p = probe.add(1, wall(), kPlace);
    ASSERT_NE(p, 0u);
    const size_t full = probe.body(p)->cage.tets.tets.size(), coarse = probe.body(p)->coarseCage.tets.tets.size();
    ASSERT_GT(coarse, 0u);
    ASSERT_LT(coarse, full);

    o.zones.tetBudget = coarse; // room for the coarse cage only
    khy::WakeBodies small(o);
    const uint32_t id = small.add(1, wall(), kPlace);
    const khy::WakeBodies::Hit h = small.hit(kHit, kPush, 0.1f, kEye);
    EXPECT_TRUE(h.woke);
    EXPECT_TRUE(h.coarse);
    EXPECT_TRUE(small.body(id)->onCoarse);
    EXPECT_EQ(small.zones().awakeTets(), coarse);

    o.zones.tetBudget = coarse - 1; // no room at all: the caller's fallback takes the hit
    khy::WakeBodies none(o);
    const uint32_t n = none.add(1, wall(), kPlace);
    const khy::WakeBodies::Hit r = none.hit(kHit, kPush, 0.1f, kEye);
    EXPECT_EQ(r.zone, n);
    EXPECT_TRUE(r.refused);
    EXPECT_FALSE(r.woke);
    EXPECT_FALSE(none.body(n)->solver);
}

TEST(WakeBodies, ADentPastTheBreakDepthBreaksItOnce) {
    khy::WakeBodyOptions o = springs();
    o.breakDepth = 0.03f;
    khy::WakeBodies bodies(o);
    const uint32_t id = bodies.add(1, wall(), kPlace);
    EXPECT_TRUE(bodies.hit(kHit, kPush, 0.15f, kEye).woke);
    std::vector<uint32_t> broke;
    for (int i = 0; i < 120 && broke.empty(); ++i) {
        bodies.update(1.0f / 60.0f);
        broke = bodies.takeBroken();
    }
    ASSERT_EQ(broke.size(), 1u) << "a 15 cm dent past a 3 cm break depth breaks it";
    EXPECT_EQ(broke[0], id);
    EXPECT_TRUE(bodies.body(id)->broken);
    EXPECT_EQ(bodies.zones().awakeTets(), 0u);
    EXPECT_TRUE(bodies.takeBroken().empty()) << "once";
    EXPECT_FALSE(bodies.hit(kHit, kPush, 0.1f, kEye).woke) << "broken, it no longer wakes";
}

TEST(WakeBodies, OnlyTheOneGivenABreakDepthBreaks) {
    khy::WakeBodies bodies(springs()); // the options' break depth 0: nothing breaks
    const uint32_t steel = bodies.add(1, wall(), kPlace);
    const uint32_t brick = bodies.add(2, wall(), glm::translate(glm::mat4(1.0f), glm::vec3(-5.0f, 0.0f, 3.0f)));
    bodies.setBreakDepth(brick, 0.03f);
    EXPECT_TRUE(bodies.hit(kHit, kPush, 0.15f, kEye).woke);
    EXPECT_TRUE(bodies.hit(kHit - glm::vec3(10.0f, 0.0f, 0.0f), kPush, 0.15f, kEye).woke);
    std::vector<uint32_t> broke;
    for (int i = 0; i < 120; ++i) {
        bodies.update(1.0f / 60.0f);
        for (uint32_t id : bodies.takeBroken()) broke.push_back(id);
    }
    ASSERT_EQ(broke.size(), 1u);
    EXPECT_EQ(broke[0], brick);
    EXPECT_FALSE(bodies.body(steel)->broken) << "the same dent only bends the one with no break depth";
}

TEST(WakeBodies, WithBakeOffASettledOneOnlyRests) {
    khy::WakeBodyOptions o = springs();
    o.zones.bake = false;
    khy::WakeBodies bodies(o);
    const uint32_t id = bodies.add(1, wall(), kPlace);
    EXPECT_TRUE(bodies.hit(kHit, kPush, 0.1f, kEye).woke);
    ASSERT_TRUE(settle(bodies, id, 6.0f));
    EXPECT_EQ(bodies.zones().state(id), khy::WakeZones::State::Resting);
    EXPECT_TRUE(bodies.body(id)->solver) << "resting keeps its solver (and its tets)";
    EXPECT_GT(bodies.zones().awakeTets(), 0u);
    EXPECT_EQ(bodies.body(id)->bakes, 0u);
    // Not baked: the still mesh is as made, the dent only in what is drawn now.
    EXPECT_LT(dentIn(bodies.body(id)->dented.rest), 0.005f);
    float drawn = 0.0f;
    for (const auto& part : bodies.body(id)->dented.positions)
        for (const glm::vec3& v : part)
            if (std::abs(v.x) < 0.4f && std::abs(v.y - 0.8f) < 0.4f && v.z > 0.0f) drawn = std::max(drawn, 0.15f - v.z);
    EXPECT_GT(drawn, 0.02f);
    bodies.clear();
    EXPECT_EQ(bodies.size(), 0u);
    EXPECT_EQ(bodies.zones().size(), 0u);
}
