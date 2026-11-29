// Stylised textures (kke/TextureStyle.h): a noisy photo-like picture made flatter, with its edges kept.
#include "kke/TextureStyle.h"

#include <nlohmann/json.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <set>
#include <vector>

namespace {

// Left half a grainy brown (dirt), right half a grainy green (grass): grain on two flat areas and one sharp edge.
std::vector<uint8_t> dirtAndGrass(uint32_t w, uint32_t h) {
    std::vector<uint8_t> px(size_t(w) * h * 4);
    uint32_t rng = 7;
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            rng = rng * 1664525u + 1013904223u;
            const int grain = int((rng >> 24) % 61) - 30;
            const bool left = x < w / 2;
            const int base[3] = { left ? 120 : 70, left ? 85 : 130, left ? 55 : 50 };
            uint8_t* p = &px[(size_t(y) * w + x) * 4];
            for (int k = 0; k < 3; ++k) p[k] = uint8_t(std::clamp(base[k] + grain, 0, 255));
            p[3] = 200;
        }
    return px;
}

// The spread of brightness over an area (standard deviation, 0..255).
double spread(const std::vector<uint8_t>& px, uint32_t w, uint32_t x0, uint32_t x1, uint32_t y0, uint32_t y1) {
    double s = 0.0, s2 = 0.0, n = 0.0;
    for (uint32_t y = y0; y < y1; ++y)
        for (uint32_t x = x0; x < x1; ++x) {
            const uint8_t* p = &px[(size_t(y) * w + x) * 4];
            const double l = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
            s += l;
            s2 += l * l;
            n += 1.0;
        }
    return std::sqrt(std::max(0.0, s2 / n - (s / n) * (s / n)));
}

} // namespace

TEST(TextureStyle, FlattensTheGrainAndKeepsTheEdge) {
    const uint32_t w = 256, h = 256;
    std::vector<uint8_t> px = dirtAndGrass(w, h);
    const double before = spread(px, w, 16, 112, 16, 240);
    kke::TextureStyle cartoon;
    // The smooth alone: steps laid on grain that sits near a step's edge turn it into flecks (at 256 px the radius is
    // only 2 px); the steps are checked in their own test.
    cartoon.levels = 0;
    cartoon.soften = 0.6f;
    kke::stylizeImage(px.data(), w, h, cartoon);
    const double after = spread(px, w, 16, 112, 16, 240);
    std::printf("[ style ] grain spread %.1f -> %.1f\n", before, after);
    EXPECT_LT(after, before * 0.5) << "the grain is smoothed away";
    // The edge stays sharp: the columns either side of it are still dirt and grass.
    const uint8_t* l = &px[(size_t(128) * w + w / 2 - 2) * 4];
    const uint8_t* r = &px[(size_t(128) * w + w / 2 + 1) * 4];
    EXPECT_GT(l[0], l[1]) << "dirt: more red than green";
    EXPECT_GT(r[1], r[0]) << "grass: more green than red";
    EXPECT_EQ(px[3], 200) << "alpha kept";
}

TEST(TextureStyle, StrengthZeroLeavesItAndStepsAreFew) {
    const uint32_t w = 64, h = 64;
    std::vector<uint8_t> px = dirtAndGrass(w, h), same = px;
    kke::TextureStyle none;
    none.strength = 0.0f;
    EXPECT_TRUE(none.isNone());
    kke::stylizeImage(px.data(), w, h, none);
    EXPECT_EQ(px, same);
    // Hard steps, no smoothing: few distinct brightness values.
    kke::TextureStyle steps;
    steps.soften = 0.0f;
    steps.levels = 4;
    steps.stepSoftness = 0.0f;
    steps.saturation = 1.0f;
    kke::stylizeImage(px.data(), w, h, steps);
    std::set<int> lumas;
    for (size_t i = 0; i < size_t(w) * h; ++i) lumas.insert(int(std::lround((0.2126 * px[i * 4] + 0.7152 * px[i * 4 + 1] + 0.0722 * px[i * 4 + 2]) / 8.0)));
    EXPECT_LE(lumas.size(), 8u) << "4 steps (rounding spreads each over a value or two)";
}

TEST(TextureStyle, RulesByPathMostSpecificWinsAndDataRoundTrips) {
    kke::TextureStyles rules;
    kke::TextureStyle all, ground;
    all.levels = 6;
    ground.levels = 3;
    rules.set("*", all);
    rules.set("*/ground/*", ground);
    EXPECT_TRUE(kke::TextureStyles::matches("*/ground/*", "assets/ground/dirt.png"));
    EXPECT_FALSE(kke::TextureStyles::matches("*/ground/*", "assets/walls/brick.png"));
    ASSERT_NE(rules.find("assets/ground/dirt.png"), nullptr);
    EXPECT_EQ(rules.find("assets/ground/dirt.png")->levels, 3) << "the more specific rule";
    EXPECT_EQ(rules.find("assets/walls/brick.png")->levels, 6) << "the game-wide one";
    kke::TextureStyles back;
    std::string why;
    ASSERT_TRUE(back.fromJson(rules.toJson(), &why)) << why;
    EXPECT_EQ(back.find("x/ground/y.png")->levels, 3);
    EXPECT_FALSE(back.fromJson(nlohmann::json{ { "*", { { "levls", 3 } } } }, &why));
    EXPECT_NE(why.find("levls"), std::string::npos);
    const uint64_t rev = rules.revision();
    rules.remove("*");
    EXPECT_GT(rules.revision(), rev);
    EXPECT_EQ(rules.find("a/b.png"), nullptr);
}

TEST(TextureStyle, CostOfA1kPicture) {
    const uint32_t w = 1024, h = 1024;
    std::vector<uint8_t> px = dirtAndGrass(w, h);
    kke::TextureStyle cartoon;
    const auto t0 = std::chrono::steady_clock::now();
    kke::stylizeImage(px.data(), w, h, cartoon);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::printf("[ style ] 1024x1024 stylised once at load: %.0f ms (soften %.1f: radius %d px)\n", ms, double(cartoon.soften),
                int(std::lround(cartoon.soften * 1024.0f / 64.0f)));
    EXPECT_LT(ms, 5000.0);
}
