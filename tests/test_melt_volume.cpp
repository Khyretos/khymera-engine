#include <map>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "kke/MeltVolume.h"
#include "kke/ParticleFluid.h"

#include <gtest/gtest.h>

namespace {
kke::MeltVolume makeCube() {
    kke::MeltVolume v(glm::ivec3(10), glm::vec3(-0.5f, 0.0f, -0.5f), 0.1f);
    v.fillBox(glm::vec3(-0.3f, 0.0f, -0.3f), glm::vec3(0.3f, 0.6f, 0.3f), -10.0f);
    v.material().meltingPoint = 0.0f;
    return v;
}
} // namespace

TEST(MeltVolume, SurfaceIsClosedAroundTheSolid) {
    kke::MeltVolume v = makeCube();
    ASSERT_TRUE(v.rebuildMesh());
    EXPECT_FALSE(v.rebuildMesh()); // nothing changed: no rebuild
    ASSERT_GT(v.meshIndices().size(), 0u);
    const glm::vec3 c(0.0f, 0.3f, 0.0f);
    size_t outward = 0;
    for (size_t i = 0; i < v.meshPositions().size(); ++i) {
        const glm::vec3& p = v.meshPositions()[i];
        EXPECT_LT(glm::length(p - c), 0.7f);
        outward += glm::dot(p - c, v.meshNormals()[i]) > 0.0f;
    }
    EXPECT_GT(outward, v.meshPositions().size() * 9 / 10);
    // Every edge used by exactly two triangles = watertight.
    std::map<std::pair<uint32_t, uint32_t>, int> edges;
    const auto& ix = v.meshIndices();
    for (size_t t = 0; t < ix.size(); t += 3)
        for (int e = 0; e < 3; ++e) {
            uint32_t a = ix[t + static_cast<size_t>(e)], b = ix[t + static_cast<size_t>((e + 1) % 3)];
            ++edges[{ std::min(a, b), std::max(a, b) }];
        }
    for (const auto& [e, n] : edges) EXPECT_EQ(n, 2);
}

TEST(MeltVolume, SignedDistanceSign) {
    kke::MeltVolume v = makeCube();
    glm::vec3 n;
    EXPECT_LT(v.signedDistance(glm::vec3(0.0f, 0.3f, 0.0f), n), 0.0f);
    EXPECT_GT(v.signedDistance(glm::vec3(0.0f, 0.9f, 0.0f), n), 0.0f);
    EXPECT_GT(v.signedDistance(glm::vec3(0.0f, 0.75f, 0.0f), n), 0.0f);
    EXPECT_GT(n.y, 0.5f); // above the top: normal points up
}

TEST(MeltVolume, HotLiquidMeltsItAndMeltBecomesLiquid) {
    kke::MeltVolume v = makeCube();
    kke::ParticleFluid::Params fp;
    fp.radius = 0.03f;
    kke::ParticleFluid fluid(fp, 2000);
    fluid.addCollider([&](const glm::vec3& p, glm::vec3& n) { return v.signedDistance(p, n); });
    // A blanket of 1200 C "lava" on top.
    for (int x = -4; x <= 4; ++x)
        for (int z = -4; z <= 4; ++z) fluid.add(glm::vec3(static_cast<float>(x) * 0.06f, 0.65f, static_cast<float>(z) * 0.06f), glm::vec3(0.0f), 1200.0f, 0);
    const size_t lava = fluid.size();
    size_t emitted = 0;
    for (int i = 0; i < 120; ++i) {
        fluid.step(1.0f / 60.0f);
        emitted += v.step(1.0f / 60.0f, fluid);
    }
    EXPECT_LT(v.solidFraction(), 1.0f);
    EXPECT_GT(emitted, 0u);
    EXPECT_EQ(fluid.size(), lava + emitted);
    EXPECT_LT(fluid.temperatures()[0], 1200.0f); // the lava lost heat to the ice
}

TEST(MeltVolume, NoHeatNoMelt) {
    kke::MeltVolume v = makeCube();
    kke::ParticleFluid fluid(kke::ParticleFluid::Params{}, 10);
    for (int i = 0; i < 60; ++i) v.step(1.0f / 60.0f, fluid);
    EXPECT_FLOAT_EQ(v.solidFraction(), 1.0f);
}

// Regression (user report: melt "fills an invisible cube" before it flows):
// the grid's own boundary must not act as a wall. Just outside the grid the
// distance field has to keep growing, not collapse to one cell.
TEST(MeltVolume, GridBoundaryIsNotAWall) {
    kke::MeltVolume v = makeCube(); // grid x in [-0.5, 0.5], block x in [-0.3, 0.3]
    glm::vec3 n;
    for (float x : { 0.45f, 0.5f, 0.55f, 0.58f }) {
        float d = v.signedDistance(glm::vec3(x, 0.05f, 0.0f), n);
        EXPECT_GT(d, 0.12f) << "x=" << x;      // ~x - 0.3 away from the block
        EXPECT_GT(n.x, 0.5f) << "x=" << x;     // and pointing away from it
    }
    // A droplet sliding off the block's side keeps going outward.
    kke::ParticleFluid::Params fp;
    fp.radius = 0.03f;
    kke::ParticleFluid fluid(fp, 10);
    fluid.addCollider([&](const glm::vec3& p, glm::vec3& nn) { return v.signedDistance(p, nn); });
    fluid.add(glm::vec3(0.4f, 0.03f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), 20.0f, 0);
    for (int i = 0; i < 60; ++i) fluid.step(1.0f / 60.0f);
    EXPECT_GT(fluid.positions()[0].x, 0.6f);
}

// Kees's report: "some pieces keep floating". A piece with nothing under
// it falls and lands on what's below; what stands on the ground stays.
TEST(MeltVolume, LoosePiecesFallAndLand) {
    kke::MeltVolume v(glm::ivec3(10), glm::vec3(-0.5f, 0.0f, -0.5f), 0.1f);
    v.fillBox(glm::vec3(-0.3f, 0.0f, -0.3f), glm::vec3(0.3f, 0.2f, 0.3f), -10.0f); // a slab on the ground (2 cells)
    v.fillBox(glm::vec3(-0.1f, 0.6f, -0.1f), glm::vec3(0.1f, 0.8f, 0.1f), -10.0f); // a lump in the air above it
    v.material().meltingPoint = 0.0f;
    EXPECT_GT(v.density(glm::vec3(0.0f, 0.7f, 0.0f)), 0.9f);
    float t = 0.0f;
    for (int i = 0; i < 120 && (i < 2 || v.fallingVoxels() > 0); ++i, t += 1.0f / 60.0f) v.collapse(1.0f / 60.0f);
    EXPECT_EQ(v.fallingVoxels(), 0u) << "it landed";
    EXPECT_LT(t, 1.0f) << "a 40 cm drop takes about 0.3 s";
    EXPECT_LT(v.density(glm::vec3(0.0f, 0.7f, 0.0f)), 0.1f) << "nothing left in the air";
    EXPECT_GT(v.density(glm::vec3(0.0f, 0.25f, 0.0f)), 0.9f) << "resting on the slab";
    EXPECT_GT(v.density(glm::vec3(0.25f, 0.05f, 0.25f)), 0.9f) << "the slab didn't move";
    EXPECT_NEAR(v.solidFraction(), 1.0f, 1e-4f) << "nothing lost on the way down";
    // At rest, collapse() leaves it alone.
    v.rebuildMesh();
    v.collapse(1.0f / 60.0f);
    EXPECT_FALSE(v.rebuildMesh());
}

TEST(MeltVolume, SoftMaterialSagsIntoAHole) {
    kke::MeltVolume v(glm::ivec3(6, 8, 6), glm::vec3(-0.3f, 0.0f, -0.3f), 0.1f);
    // A bridge: two legs and a deck, warm enough to be soft but not melting.
    v.fillBox(glm::vec3(-0.3f, 0.0f, -0.1f), glm::vec3(-0.1f, 0.6f, 0.1f), 55.0f);
    v.fillBox(glm::vec3(0.1f, 0.0f, -0.1f), glm::vec3(0.3f, 0.6f, 0.1f), 55.0f);
    v.fillBox(glm::vec3(-0.3f, 0.4f, -0.1f), glm::vec3(0.3f, 0.6f, 0.1f), 55.0f);
    v.material().meltingPoint = 60.0f;
    v.material().softening = 15.0f;
    v.material().sagSpeed = 0.5f;
    EXPECT_LT(v.density(glm::vec3(0.0f, 0.05f, 0.0f)), 0.1f);
    for (int i = 0; i < 120; ++i) v.collapse(1.0f / 60.0f);
    EXPECT_GT(v.density(glm::vec3(0.0f, 0.05f, 0.0f)), 0.9f) << "the middle of the deck sagged all the way down";
    EXPECT_LT(v.density(glm::vec3(0.0f, 0.55f, 0.0f)), 0.1f) << "and left a dip where it was";
    EXPECT_GT(v.density(glm::vec3(-0.25f, 0.55f, 0.0f)), 0.9f) << "the deck over the legs stays";
    EXPECT_EQ(v.fallingVoxels(), 0u);
}

namespace {

// A mushroom of ice: a 50 x 25 x 50 cm cap on a square neck `neck` metres
// wide and 25 cm tall, 2.5 cm voxels. The neck at `neckTemp` degrees.
kke::MeltVolume mushroom(float neck, float neckTemp) {
    kke::MeltVolume v(glm::ivec3(24), glm::vec3(-0.3f, 0.0f, -0.3f), 0.025f);
    v.material().meltingPoint = 0.0f;
    v.material().weakening = 5.0f;
    v.fillBox(glm::vec3(-0.25f, 0.25f, -0.25f), glm::vec3(0.25f, 0.5f, 0.25f), -15.0f);
    v.fillBox(glm::vec3(-neck * 0.5f, 0.0f, -neck * 0.5f), glm::vec3(neck * 0.5f, 0.25f, neck * 0.5f), neckTemp);
    return v;
}

// Height of the middle of what is solid.
float solidHeight(const kke::MeltVolume& v) {
    float sum = 0.0f, w = 0.0f;
    for (int z = 0; z < 24; ++z)
        for (int y = 0; y < 24; ++y)
            for (int x = 0; x < 24; ++x) {
                const glm::vec3 p = glm::vec3(-0.3f, 0.0f, -0.3f) + (glm::vec3(x, y, z) + 0.5f) * 0.025f;
                const float d = v.density(p);
                sum += d * p.y;
                w += d;
            }
    return w > 0.0f ? sum / w : 0.0f;
}

size_t settle(kke::MeltVolume& v, float seconds, double* worstMs = nullptr) {
    size_t gave = 0;
    for (float t = 0.0f; t < seconds; t += 1.0f / 60.0f) {
        gave += v.carryWeight(1.0f / 60.0f, nullptr);
        v.collapse(1.0f / 60.0f);
        if (worstMs) *worstMs = std::max(*worstMs, v.weightStats().ms);
    }
    return gave;
}

} // namespace

TEST(MeltVolume, ACapOnAThickColdNeckStands) {
    kke::MeltVolume v = mushroom(0.25f, -15.0f);
    const float h0 = solidHeight(v);
    double worst = 0.0;
    EXPECT_EQ(settle(v, 2.0f, &worst), 0u);
    EXPECT_NEAR(solidHeight(v), h0, 1e-4f);
    EXPECT_LT(v.weightStats().worst, 1.0f);
    EXPECT_GT(v.weightStats().nodes, 100u);
    std::printf("[ mushroom ] %zu bricks, %zu joints: worst step %.3f ms (of 16.7 ms at 60 fps); worst joint at %.0f%% of its limit\n", v.weightStats().nodes,
                v.weightStats().bonds, worst, double(v.weightStats().worst * 100.0f));
}

TEST(MeltVolume, ACapOnANeckNearMeltingSinksAsTheNeckGivesWay) {
    // The same neck, a degree under melting: it has lost most of its
    // strength and can't carry the cap any more (before: it stood for ever).
    kke::MeltVolume v = mushroom(0.25f, -1.0f);
    const float h0 = solidHeight(v);
    EXPECT_GT(settle(v, 4.0f), 0u);
    EXPECT_GT(v.weightStats().crushed, 0u);
    EXPECT_LT(solidHeight(v), h0 - 0.05f) << "the cap came down";
    EXPECT_GT(v.density(glm::vec3(0.2f, 0.05f, 0.2f)), 0.5f) << "and sits on the ground";
    EXPECT_EQ(v.fallingVoxels(), 0u);
}

TEST(MeltVolume, AThinStalkCantHoldACapEvenCold) {
    kke::MeltVolume v = mushroom(0.05f, -15.0f);
    EXPECT_GT(settle(v, 4.0f), 0u);
    EXPECT_LT(v.density(glm::vec3(0.2f, 0.3f, 0.2f)), 0.5f) << "the cap's corner left its place";
    EXPECT_GT(v.density(glm::vec3(0.2f, 0.05f, 0.2f)), 0.5f) << "it is on the ground";
}

TEST(MeltVolume, AnOverhangTooLongBreaksOffAndFalls) {
    kke::MeltVolume v(glm::ivec3(24), glm::vec3(-0.3f, 0.0f, -0.3f), 0.025f);
    v.material().meltingPoint = 0.0f;
    // A pillar with a long thin shelf sticking out of its top.
    v.fillBox(glm::vec3(-0.3f, 0.0f, -0.1f), glm::vec3(-0.15f, 0.5f, 0.1f), -15.0f);
    v.fillBox(glm::vec3(-0.15f, 0.45f, -0.1f), glm::vec3(0.3f, 0.5f, 0.1f), -15.0f);
    EXPECT_GT(settle(v, 3.0f), 0u);
    EXPECT_GT(v.weightStats().broken, 0u) << "bent off, not crushed";
    EXPECT_LT(v.density(glm::vec3(0.25f, 0.475f, 0.0f)), 0.5f) << "its tip isn't up there any more";
    EXPECT_GT(v.density(glm::vec3(-0.2f, 0.25f, 0.0f)), 0.5f) << "the pillar stands";
}

TEST(MeltVolume, WithoutWeightAThinStalkStandsAsBefore) {
    kke::MeltVolume v = mushroom(0.05f, -15.0f);
    v.material().carriesWeight = false;
    const float h0 = solidHeight(v);
    EXPECT_EQ(settle(v, 2.0f), 0u);
    EXPECT_NEAR(solidHeight(v), h0, 1e-4f);
}

namespace {

// The melt demo's pour (games/melt_demo): a 1200 C stream from 1.5 m onto
// the middle of a block of ice, `seconds` long. Returns the block.
struct Pour {
    kke::ParticleFluid fluid;
    kke::MeltVolume block;
    Pour() : fluid(params(), 3000), block(glm::ivec3(24), glm::vec3(-0.3f, 0.0f, -0.3f), 0.025f) {
        kke::FluidMaterial lava;
        lava.viscosityHot = 0.03f;
        lava.viscosityCold = 0.15f;
        lava.hotTemperature = 1200.0f;
        lava.solidifyTemperature = 550.0f;
        fluid.setMaterial(0, lava);
        kke::FluidMaterial water;
        water.viscosityHot = 0.01f;
        water.viscosityCold = 0.02f;
        water.hotTemperature = 100.0f;
        fluid.setMaterial(1, water);
        kke::MeltMaterial& mm = block.material();
        mm.meltingPoint = 0.0f;
        mm.heatCapacity = 1.0f;
        mm.meltRate = 0.002f;
        mm.conduction = 1.5f;
        mm.liquidMaterial = 1;
        mm.liquidTemperature = 2.0f;
        mm.liquidHeatCapacity = 3.0f;
        mm.weakening = 4.0f;
        fluid.addCollider([this](const glm::vec3& p, glm::vec3& n) { return block.signedDistance(p, n); });
    }
    static kke::ParticleFluid::Params params() {
        kke::ParticleFluid::Params fp;
        fp.radius = 0.03f;
        fp.boundsMin = glm::vec3(-2.8f, -1.0f, -2.8f);
        fp.boundsMax = glm::vec3(2.8f, 10.0f, 2.8f);
        fp.ambientTemperature = 20.0f;
        fp.coolingRate = 0.05f;
        fp.heatDiffusion = 3.0f;
        fp.friction = 0.02f;
        fp.substeps = 2;
        return fp;
    }
    void run(float seconds, const char* what, glm::vec2 spout = glm::vec2(0.0f)) {
        uint32_t rng = 12345;
        auto rnd = [&rng] {
            rng ^= rng << 13;
            rng ^= rng >> 17;
            rng ^= rng << 5;
            return (rng >> 8) * (1.0f / 16777216.0f);
        };
        float acc = 0.0f;
        const bool log = std::getenv("KKE_MELT_TEST_LOG") != nullptr;
        for (int i = 0; i < int(seconds * 60.0f); ++i) {
            for (acc += 120.0f / 60.0f; acc >= 1.0f; acc -= 1.0f) {
                const float a = rnd() * 6.2831853f, r = std::sqrt(rnd()) * 0.04f;
                fluid.add(glm::vec3(spout.x + std::cos(a) * r, 1.5f + rnd() * 0.03f, spout.y + std::sin(a) * r), glm::vec3(0.0f, -1.5f, 0.0f), 1200.0f, 0);
            }
            fluid.step(1.0f / 60.0f);
            block.step(1.0f / 60.0f, fluid);
            if (log && i % 60 == 0) {
                const auto& w = block.weightStats();
                std::printf("%s t %.0f: block %.0f%% falling %zu crushed %zu broken %zu worst %.0f%% top %.2f mid %.2f low %.2f\n", what, i / 60.0, double(block.solidFraction() * 100.0f),
                            block.fallingVoxels(), w.crushed, w.broken, double(w.worst * 100.0f), double(block.density(glm::vec3(0.0f, 0.45f, 0.0f))),
                            double(block.density(glm::vec3(0.2f, 0.4f, 0.0f))), double(block.density(glm::vec3(-0.2f, 0.15f, -0.2f))));
            }
        }
    }
};

} // namespace

TEST(MeltVolume, AnArchStandsColdAndFallsWhenLavaEatsALeg) {
    // A bridge: a deck over a gap on two legs. Cold, carrying its weight, it
    // stands. Lava pooled round the right leg eats it: the deck can't hang
    // off the left leg alone and its right half comes down, instead of
    // floating on until it melts.
    float right[2] = { 0.0f, 0.0f };
    size_t gave = 0;
    for (int weight = 0; weight < 2; ++weight) {
        Pour p;
        p.block.material().carriesWeight = weight == 1;
        p.block.fillBox(glm::vec3(-0.25f, 0.0f, -0.1f), glm::vec3(0.25f, 0.5f, 0.1f), -15.0f);
        p.block.carveBox(glm::vec3(-0.15f, -0.1f, -0.2f), glm::vec3(0.15f, 0.3f, 0.2f));
        if (weight) {
            settle(p.block, 1.0f);
            EXPECT_EQ(p.block.weightStats().crushed + p.block.weightStats().broken, 0u) << "a cold arch holds itself up";
            EXPECT_GT(p.block.density(glm::vec3(0.0f, 0.4f, 0.0f)), 0.5f);
        }
        p.run(10.0f, weight ? "arch weight" : "arch no weight", glm::vec2(0.4f, 0.0f));
        for (float x : { 0.0f, 0.1f }) right[weight] += p.block.density(glm::vec3(x, 0.4f, 0.0f)) * 0.5f;
        if (weight) gave = p.block.weightStats().crushed + p.block.weightStats().broken;
    }
    EXPECT_GT(gave, 0u);
    EXPECT_LT(right[1], right[0] - 0.2f) << "with weight " << right[1] << ", without " << right[0];
}

TEST(MeltVolume, LavaPooledRoundAStalkBringsTheCapDown) {
    // Lava poured beside a cap on a stalk pools on the ground and eats the
    // stalk: carrying its weight, the cap comes down onto what is left.
    float height[2] = { 0.0f, 0.0f };
    for (int weight = 0; weight < 2; ++weight) {
        Pour p;
        p.block.material().carriesWeight = weight == 1;
        p.block.fillBox(glm::vec3(-0.25f, 0.25f, -0.25f), glm::vec3(0.25f, 0.5f, 0.25f), -15.0f);
        p.block.fillBox(glm::vec3(-0.125f, 0.0f, -0.125f), glm::vec3(0.125f, 0.25f, 0.125f), -15.0f);
        p.run(10.0f, weight ? "cap weight" : "cap no weight", glm::vec2(0.4f, 0.0f));
        height[weight] = solidHeight(p.block);
    }
    EXPECT_LT(height[1], height[0] - 0.03f) << "with weight " << height[1] << ", without " << height[0];
}
