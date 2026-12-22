// khy::GrassField's CPU side (engine/src/GrassField.cpp): where blades stand and how many are kept with distance.
// The drawing itself is checked by running the engine (tests/CMakeLists.txt's header says why).
#include "khy/GrassField.h"

#include <gtest/gtest.h>

#include <set>
#include <utility>

namespace {

khy::GrassGround flat(float, float) {
    khy::GrassGround g;
    g.cover = 1.0f;
    return g;
}

TEST(GrassField, KeepFallsFromAllToASixteenth) {
    khy::GrassSettings s;
    s.fullDensityTo = 10.0f;
    s.radius = 50.0f;
    EXPECT_FLOAT_EQ(khy::GrassField::keepAt(s, 0.0f), 1.0f);
    EXPECT_FLOAT_EQ(khy::GrassField::keepAt(s, 10.0f), 1.0f);
    EXPECT_NEAR(khy::GrassField::keepAt(s, 30.0f), 0.25f, 1e-5f);
    EXPECT_NEAR(khy::GrassField::keepAt(s, 50.0f), 1.0f / 16.0f, 1e-6f);
    float last = 1.0f;
    for (int dStep = 0; float(dStep) * 0.5f <= 60.0f; ++dStep) {
        const float d = float(dStep) * 0.5f;
        const float k = khy::GrassField::keepAt(s, d);
        EXPECT_LE(k, last + 1e-6f) << d;
        last = k;
    }
}

TEST(GrassField, DensityMatchesTheSettingAndStaysInTheChunk) {
    khy::GrassSettings s;
    s.density = 40.0f;
    s.chunk = 8.0f;
    const auto blades = khy::GrassField::bladesIn(s, flat, 2, -3, 0);
    const float want = s.density * s.chunk * s.chunk; // 2560
    EXPECT_GT(float(blades.size()), want * 0.9f);
    EXPECT_LT(float(blades.size()), want * 1.2f);
    for (const auto& b : blades) {
        EXPECT_GE(b.root.x, 16.0f);
        EXPECT_LT(b.root.x, 24.0f);
        EXPECT_GE(b.root.z, -24.0f);
        EXPECT_LT(b.root.z, -16.0f);
        EXPECT_GT(b.scale, 0.0f);
    }
}

// A farther level holds a subset of a nearer one's blades (so nothing pops when a chunk is built again finer),
// about half as many each level.
TEST(GrassField, LevelsAreNestedHalves) {
    khy::GrassSettings s;
    std::set<std::pair<float, float>> finer;
    for (const auto& b : khy::GrassField::bladesIn(s, flat, 0, 0, 0)) finer.insert({ b.root.x, b.root.z });
    for (int lod = 1; lod <= 4; ++lod) {
        const auto coarse = khy::GrassField::bladesIn(s, flat, 0, 0, lod);
        const float share = float(coarse.size()) / float(finer.size());
        EXPECT_NEAR(share, 1.0f / float(1 << lod), 0.25f / float(1 << lod)) << lod;
        for (const auto& b : coarse) EXPECT_TRUE(finer.count({ b.root.x, b.root.z })) << lod;
    }
}

TEST(GrassField, NoBladesWithoutCoverAndSameSeedSameField) {
    khy::GrassSettings s;
    const auto none = khy::GrassField::bladesIn(s, [](float, float) { return khy::GrassGround{}; }, 0, 0, 0);
    EXPECT_TRUE(none.empty());
    const auto a = khy::GrassField::bladesIn(s, flat, 1, 1, 0), b = khy::GrassField::bladesIn(s, flat, 1, 1, 0);
    ASSERT_EQ(a.size(), b.size());
    for (size_t i = 0; i < a.size(); ++i) EXPECT_EQ(a[i].root, b[i].root);
    s.seed = 2;
    const auto c = khy::GrassField::bladesIn(s, flat, 1, 1, 0);
    EXPECT_FALSE(!c.empty() && c[0].root == a[0].root);
}

} // namespace
