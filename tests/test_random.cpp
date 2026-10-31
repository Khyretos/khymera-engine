#include "kke/Random.h"

#include <gtest/gtest.h>

#include <set>

using namespace kke;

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
