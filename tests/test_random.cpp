#include "khy/Random.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <set>

using namespace khy;

TEST(Random, SessionSeedCanBeSetAndStays) {
    setSessionSeed(0xC0FFEEull);
    EXPECT_EQ(sessionSeed(), 0xC0FFEEull);
    EXPECT_EQ(sessionSeed(), 0xC0FFEEull);
}

TEST(Random, DerivedSeedsDependOnNameAndSeed) {
    EXPECT_EQ(deriveSeed(1, "lua"), deriveSeed(1, "lua"));
    EXPECT_NE(deriveSeed(1, "lua"), deriveSeed(1, "loot"));
    EXPECT_NE(deriveSeed(1, "lua"), deriveSeed(2, "lua"));
    std::set<uint64_t> seen;
    for (uint64_t s = 0; s < 1000; ++s) seen.insert(deriveSeed(s, "ai"));
    EXPECT_EQ(seen.size(), 1000u);
}

TEST(Random, Splitmix64IsTheReferenceAlgorithm) {
    // Reference outputs of splitmix64 seeded with 0 (Vigna's splitmix64.c),
    // so seeds derive the same everywhere.
    uint64_t state = 0;
    auto next = [&] {
        const uint64_t out = splitmix64(state);
        state += 0x9e3779b97f4a7c15ull;
        return out;
    };
    EXPECT_EQ(next(), 0xe220a8397b1dcdafull);
    EXPECT_EQ(next(), 0x6e789e6aa1b965f4ull);
    EXPECT_EQ(next(), 0x06c45d188009454full);
    static_assert(deriveSeed(7, "x") == deriveSeed(7, "x"), "constexpr");
}

TEST(Random, Pcg32MatchesTheReferenceOutput) {
    // pcg32-demo: pcg32_srandom(42, 54), then the first six numbers.
    Rng r(42u, 54u);
    const uint32_t expected[] = {0xa15c02b7u, 0x7b47f409u, 0xba1d3330u, 0x83d2f293u, 0xbfa4784bu, 0xcbed606eu};
    for (uint32_t e : expected) EXPECT_EQ(r.next(), e);
}

TEST(Random, SameSeedSameNumbersAndSaveLoad) {
    Rng a(7), b(7), c(8);
    for (int i = 0; i < 100; ++i) EXPECT_EQ(a.next(), b.next());
    EXPECT_NE(Rng(7).next64(), c.next64());
    const Rng::State saved = a.save();
    const uint32_t x = a.next(), y = a.next();
    a.load(saved);
    EXPECT_EQ(a.next(), x);
    EXPECT_EQ(a.next(), y);
}

TEST(Random, RangesStayInsideAndCoverTheirValues) {
    Rng r(123);
    std::set<int> faces;
    for (int i = 0; i < 6000; ++i) {
        const int d = r.range(1, 6);
        ASSERT_GE(d, 1);
        ASSERT_LE(d, 6);
        faces.insert(d);
        const float u = r.unit();
        ASSERT_GE(u, 0.0f);
        ASSERT_LT(u, 1.0f);
        const uint32_t b = r.below(10);
        ASSERT_LT(b, 10u);
    }
    EXPECT_EQ(faces.size(), 6u);
    EXPECT_EQ(r.range(5, 5), 5);
    EXPECT_EQ(r.below(0), 0u);
    const int swapped = r.range(10, 3);
    EXPECT_GE(swapped, 3);
    EXPECT_LE(swapped, 10);
}

TEST(Random, ChanceIsRoughlyRight) {
    Rng r(99);
    int hits = 0;
    for (int i = 0; i < 100000; ++i) hits += r.chance(0.25f) ? 1 : 0;
    EXPECT_NEAR(hits / 100000.0, 0.25, 0.01);
}

TEST(Random, NamedGeneratorsFollowTheSessionSeed) {
    setSessionSeed(2026);
    Rng a = Rng::named("loot"), b = Rng::named("loot"), c = Rng::named("ai");
    EXPECT_EQ(a, b);
    EXPECT_NE(a.next(), c.next());
    setSessionSeed(2027);
    EXPECT_NE(Rng::named("loot").next(), Rng(deriveSeed(2026, "loot")).next());
}

TEST(Random, TickSeedsRepeatAndDifferPerTick) {
    // A replay of tick 600 gets the seed the live run had.
    EXPECT_EQ(tickSeed(42, 600), tickSeed(42, 600));
    constexpr uint64_t atCompileTime = tickSeed(42, 600); // computable at compile time
    EXPECT_EQ(tickSeed(42, 600), atCompileTime);
    EXPECT_NE(tickSeed(42, 600), tickSeed(42, 601));
    EXPECT_NE(tickSeed(42, 600), tickSeed(43, 600));
    // Neighbouring ticks give unrelated generators, not shifted copies.
    Rng a(tickSeed(42, 1)), b(tickSeed(42, 2));
    int same = 0;
    for (int i = 0; i < 64; ++i) same += a.next() == b.next();
    EXPECT_LT(same, 2);
}

TEST(Random, GaussAndGammaHaveTheirShape) {
    Rng r(99);
    double sum = 0.0, sq = 0.0;
    float lo = 0.0f, hi = 0.0f;
    constexpr int kN = 40000;
    for (int i = 0; i < kN; ++i) {
        const float g = r.gauss();
        sum += static_cast<double>(g);
        sq += double(g) * static_cast<double>(g);
        lo = std::min(lo, g);
        hi = std::max(hi, g);
    }
    EXPECT_NEAR(sum / kN, 0.0, 0.03);
    EXPECT_NEAR(std::sqrt(sq / kN), 1.0, 0.03);
    EXPECT_GE(lo, -6.0f);
    EXPECT_LE(hi, 6.0f);
    EXPECT_LT(lo, -3.0f); // it does reach the tails
    for (const float shape : { 0.6f, 1.0f, 3.0f }) {
        double mean = 0.0;
        for (int i = 0; i < kN; ++i) {
            const float x = r.gamma(shape);
            ASSERT_GE(x, 0.0f);
            mean += static_cast<double>(x);
        }
        EXPECT_NEAR(mean / kN, static_cast<double>(shape), 0.05 * static_cast<double>(shape) + 0.02) << "Gamma(k, 1) has mean k; k = " << shape;
    }
    EXPECT_EQ(r.gamma(0.0f), 0.0f);
    // The same seed, the same numbers.
    Rng a(5), b(5);
    for (int i = 0; i < 100; ++i) ASSERT_EQ(a.gauss(), b.gauss());
}
