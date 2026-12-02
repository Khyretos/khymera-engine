#include "khy/EngineSettings.h"
#include "khy/ShadingRate.h"
#include "khy/rhi/GraphicsPipeline.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

using namespace khy;
using namespace khy::shadingrate;

TEST(ShadingRate, EncodesTheWayVulkanDoes) {
    // Vulkan: width = 2^((texel >> 2) & 3), height = 2^(texel & 3).
    EXPECT_EQ(kFull, 0);
    EXPECT_EQ(encode(0, 1), 1);  // 1x2
    EXPECT_EQ(encode(1, 0), 4);  // 2x1
    EXPECT_EQ(kHalf, 5);         // 2x2
    EXPECT_EQ(encode(2, 1), 9);  // 4x2
    EXPECT_EQ(kQuarter, 10);     // 4x4
    EXPECT_EQ(log2Width(9), 2u);
    EXPECT_EQ(log2Height(9), 1u);
}

TEST(ShadingRate, ModeNamesRoundTrip) {
    for (ShadingRateMode m : { ShadingRateMode::Off, ShadingRateMode::Foveated, ShadingRateMode::Adaptive, ShadingRateMode::Both }) {
        ShadingRateMode back = ShadingRateMode::Off;
        ASSERT_TRUE(shadingRateModeFromName(shadingRateModeName(m), back));
        EXPECT_EQ(back, m);
    }
    ShadingRateMode keep = ShadingRateMode::Both;
    EXPECT_FALSE(shadingRateModeFromName("vrs", keep));
    EXPECT_EQ(keep, ShadingRateMode::Both);
}

TEST(ShadingRate, PlayerSettingOverGame) {
    ShadingRateParams game;
    game.mode = ShadingRateMode::Foveated;
    game.strength = 0.6f;
    game.gaze = { 0.3f, 0.4f };
    // "game": the game's choice, scaled by the player's strength.
    ShadingRateParams e = effectiveShadingRate(game, "game", 1.0f);
    EXPECT_EQ(e.mode, ShadingRateMode::Foveated);
    EXPECT_FLOAT_EQ(e.strength, 0.6f);
    EXPECT_FLOAT_EQ(e.gaze.x, 0.3f);
    e = effectiveShadingRate(game, "game", 0.5f);
    EXPECT_FLOAT_EQ(e.strength, 0.3f);
    e = effectiveShadingRate(game, "game", 2.0f);
    EXPECT_FLOAT_EQ(e.strength, 1.0f); // clamped
    // "off" wins over any game.
    EXPECT_EQ(effectiveShadingRate(game, "off", 1.0f).mode, ShadingRateMode::Off);
    // A mode of the player's own, even when the game asked for none; the game's gaze stays.
    ShadingRateParams none;
    e = effectiveShadingRate(none, "adaptive", 1.0f);
    EXPECT_EQ(e.mode, ShadingRateMode::Adaptive);
    EXPECT_FLOAT_EQ(e.strength, 0.5f);
    e = effectiveShadingRate(game, "both", 1.0f);
    EXPECT_EQ(e.mode, ShadingRateMode::Both);
    EXPECT_FLOAT_EQ(e.gaze.y, 0.4f);
    // Strength 0 saves nothing: off.
    EXPECT_EQ(effectiveShadingRate(game, "game", 0.0f).mode, ShadingRateMode::Off);
    // Junk in, sane out.
    ShadingRateParams junk = game;
    junk.strength = NAN;
    junk.gaze = { NAN, 3.0f };
    e = effectiveShadingRate(junk, "nonsense", NAN);
    EXPECT_EQ(e.mode, ShadingRateMode::Foveated);
    EXPECT_FLOAT_EQ(e.strength, 0.5f);
    EXPECT_FLOAT_EQ(e.gaze.x, 0.5f);
    EXPECT_FLOAT_EQ(e.gaze.y, 0.5f);
}

TEST(ShadingRate, FoveaFullAtTheGazeCoarseAtTheEdges) {
    const glm::vec2 origin(0.0f), size(1920.0f, 1080.0f), centre(0.5f);
    for (float s : { 0.25f, 0.5f, 1.0f }) {
        EXPECT_EQ(foveatedRate({ 960.0f, 540.0f }, origin, size, centre, s), kFull) << s;
        EXPECT_NE(foveatedRate({ 4.0f, 4.0f }, origin, size, centre, s), kFull) << s; // a corner
    }
    // Strength 0: never coarse.
    EXPECT_EQ(foveatedRate({ 4.0f, 4.0f }, origin, size, centre, 0.0f), kFull);
    // 4x4 only above strength 0.5.
    EXPECT_EQ(foveatedRate({ 4.0f, 4.0f }, origin, size, centre, 0.5f), kHalf);
    EXPECT_EQ(foveatedRate({ 4.0f, 4.0f }, origin, size, centre, 1.0f), kQuarter);
    // Rings grow as strength drops.
    EXPECT_GT(fovea(0.2f).full, fovea(0.8f).full);
    EXPECT_GT(fovea(0.2f).half, fovea(0.8f).half);
    // The gaze moves the full-rate circle: looking at the left edge keeps it sharp, the right goes coarse.
    const glm::vec2 left(0.05f, 0.5f);
    EXPECT_EQ(foveatedRate({ 100.0f, 540.0f }, origin, size, left, 0.5f), kFull);
    EXPECT_NE(foveatedRate({ 1900.0f, 540.0f }, origin, size, left, 0.5f), kFull);
}

TEST(ShadingRate, EachViewHasItsOwnFovea) {
    // Split screen side by side (or two headset eyes): each half's middle is full rate.
    const glm::vec2 half(960.0f, 1080.0f), centre(0.5f);
    EXPECT_EQ(foveatedRate({ 480.0f, 540.0f }, { 0.0f, 0.0f }, half, centre, 1.0f), kFull);
    EXPECT_EQ(foveatedRate({ 1440.0f, 540.0f }, { 960.0f, 0.0f }, half, centre, 1.0f), kFull);
    // The seam between them is far from both middles.
    EXPECT_NE(foveatedRate({ 958.0f, 60.0f }, { 0.0f, 0.0f }, half, centre, 1.0f), kFull);
}

TEST(ShadingRate, AdaptiveKeepsDetailAndCoarsensFlatTiles) {
    const uint32_t n = 8;
    std::vector<float> flat(static_cast<size_t>(n) * n), stripes(static_cast<size_t>(n) * n), ramp(static_cast<size_t>(n) * n), rows(static_cast<size_t>(n) * n);
    for (uint32_t y = 0; y < n; ++y)
        for (uint32_t x = 0; x < n; ++x) {
            flat[y * n + x] = perceivedLuma(glm::vec3(0.4f));
            stripes[y * n + x] = perceivedLuma(glm::vec3((x & 1) ? 1.0f : 0.05f)); // text, a fence, a sharp edge
            ramp[y * n + x] = perceivedLuma(glm::vec3(0.3f + 0.002f * float(x + y))); // a sky gradient
            rows[y * n + x] = perceivedLuma(glm::vec3((y & 1) ? 1.0f : 0.05f)); // horizontal lines
        }
    auto rate = [&](const std::vector<float>& t, float s) {
        const glm::vec2 st = tileSteps(t.data(), n, n);
        return adaptiveRate(st.x, st.y, s);
    };
    EXPECT_EQ(rate(flat, 0.5f), kHalf);
    EXPECT_EQ(rate(flat, 1.0f), kQuarter);
    EXPECT_EQ(rate(stripes, 1.0f) & 0xC, 0); // never wider than a pixel across the stripes
    EXPECT_EQ(rate(ramp, 0.5f), kHalf);
    // Lines: full rate across them (vertically), coarse along them.
    const uint8_t r = rate(rows, 0.5f);
    EXPECT_EQ(log2Height(r), 0u);
    EXPECT_EQ(log2Width(r), 1u);
    // Strength 0: nothing is flat enough.
    EXPECT_EQ(rate(flat, 0.0f), kFull);
}

namespace {
// A tile of `n` x `n` from a colour per pixel: its luma mean steps, then the rate at `strength`.
uint8_t tileRate(uint32_t n, float strength, const std::function<glm::vec3(uint32_t, uint32_t)>& light) {
    std::vector<float> luma(static_cast<size_t>(n) * n);
    std::vector<glm::vec3> colour(luma.size());
    for (uint32_t y = 0; y < n; ++y)
        for (uint32_t x = 0; x < n; ++x) {
            luma[y * n + x] = perceivedLuma(light(x, y));
            colour[y * n + x] = perceivedColour(light(x, y));
        }
    const glm::vec2 st = tileSteps(luma.data(), n, n);
    return adaptiveRate(st.x, st.y, tileShape(colour.data(), n, n), n, n, strength);
}
} // namespace

TEST(ShadingRate, AnEdgeKeepsItsTileAtFullRate) {
    // Kees, 2026-12-02: the silk's red rim against the grey floor drawn in 8 x 8 blocks. Red silk and the grey floor
    // are nearly one brightness (the luma mean said flat, 4 x 4); in colour it is an edge. Linear colours from the stills.
    const glm::vec3 silk(0.58f, 0.012f, 0.021f), floor(0.115f, 0.127f, 0.155f);
    for (int k = 2; k <= 13; ++k) // the rim anywhere across the tile, diagonal
        EXPECT_EQ(tileRate(8, 1.0f, [&](uint32_t x, uint32_t y) { return int(x + y) < k ? silk : floor; }), kFull) << k;
    EXPECT_EQ(tileRate(8, 0.5f, [&](uint32_t x, uint32_t) { return x < 4 ? silk : floor; }), kFull);
    // Flat silk: coarse as before.
    EXPECT_EQ(tileRate(8, 1.0f, [&](uint32_t, uint32_t) { return silk; }), kQuarter);
}

TEST(ShadingRate, ASoftRampIsNotShadedInBands) {
    // The PC still after the edge fix: 8 px patches on the fold going from white to red, one brightness again (the red
    // channel changing 0.006 a pixel here). Across the ramp no coarser than its gradient allows; along it as coarse as before.
    const glm::vec3 white(0.135f), red(0.58f, 0.012f, 0.021f);
    const uint8_t r = tileRate(8, 1.0f, [&](uint32_t x, uint32_t) { return glm::mix(white, red, float(x) / 80.0f); });
    EXPECT_LE(log2Width(r), 1u);  // 2 wide at most (4 wide was the bands)
    EXPECT_EQ(log2Height(r), 2u); // along it
    // Steeper (over 10 pixels): its halves an edge apart, full rate.
    EXPECT_EQ(log2Width(tileRate(8, 1.0f, [&](uint32_t x, uint32_t) { return glm::mix(white, red, float(x) / 10.0f); })), 0u);
    // A sky still saves.
    EXPECT_EQ(tileRate(8, 1.0f, [](uint32_t x, uint32_t y) { return glm::vec3(0.3f + 0.001f * float(x + y)); }), kQuarter);
}

TEST(ShadingRate, TextureIsNeitherAnEdgeNorARamp) {
    // Crazy Brawl's field, BUILD 2026-12-02: with the strongest single step as the edge test the grass counted as edges,
    // 46% of the tiles full rate (2% before) and the shaded share 0.30 -> 0.59; the ramp cap on single steps took it to 0.79.
    // Grass goes back and forth: blades a pixel wide, bright and dark, no change across the tile.
    const auto grass = [](uint32_t x, uint32_t y) {
        const uint32_t h = (x * 7919u + y * 104729u) % 5u; // a fixed scatter of blade brightnesses
        return glm::vec3(0.08f, 0.16f, 0.05f) * (0.9f + 0.05f * float(h));
    };
    const uint32_t n = 8;
    std::vector<float> luma(static_cast<size_t>(n) * n);
    for (uint32_t y = 0; y < n; ++y)
        for (uint32_t x = 0; x < n; ++x) luma[y * n + x] = perceivedLuma(grass(x, y));
    const glm::vec2 st = tileSteps(luma.data(), n, n);
    ASSERT_NE(adaptiveRate(st.x, st.y, 1.0f), kFull); // the mean lets it shade coarse (old: 2% of the field full)
    EXPECT_EQ(tileRate(n, 1.0f, grass), adaptiveRate(st.x, st.y, 1.0f)); // and the shape keeps that
}

TEST(ShadingRate, PerceivedLumaIsBoundedAndOrdered) {
    EXPECT_FLOAT_EQ(perceivedLuma(glm::vec3(0.0f)), 0.0f);
    EXPECT_LT(perceivedLuma(glm::vec3(0.1f)), perceivedLuma(glm::vec3(0.2f)));
    EXPECT_LE(perceivedLuma(glm::vec3(1e6f)), 1.0f);
    EXPECT_FLOAT_EQ(perceivedLuma(glm::vec3(INFINITY)), 1.0f);
    EXPECT_FLOAT_EQ(perceivedLuma(glm::vec3(-5.0f)), 0.0f);
    // A dark step counts more than the same step in bright light.
    EXPECT_GT(perceivedLuma(glm::vec3(0.06f)) - perceivedLuma(glm::vec3(0.05f)), perceivedLuma(glm::vec3(5.01f)) - perceivedLuma(glm::vec3(5.0f)));
}

TEST(ShadingRate, CoarsestPerAxisAndShadedShare) {
    EXPECT_EQ(coarsest(encode(1, 0), encode(0, 2)), encode(1, 2));
    EXPECT_EQ(coarsest(kFull, kFull), kFull);
    const std::vector<uint8_t> image{ kFull, kHalf, kQuarter, encode(1, 0) };
    EXPECT_NEAR(shadedFraction(image.data(), image.size()), (1.0f + 0.25f + 0.0625f + 0.5f) / 4.0f, 1e-6f);
    EXPECT_FLOAT_EQ(shadedFraction(nullptr, 0), 1.0f);
}

TEST(ShadingRate, SettingsRoundTripAndSanitize) {
    EngineSettings s;
    EXPECT_EQ(s.graphics.shadingRate, "game");
    EXPECT_FLOAT_EQ(s.graphics.shadingRateStrength, 1.0f);
    s.graphics.shadingRate = "both";
    s.graphics.shadingRateStrength = 1.5f;
    const EngineSettings back = settingsFromJson(settingsToJson(s));
    EXPECT_EQ(back.graphics.shadingRate, "both");
    EXPECT_FLOAT_EQ(back.graphics.shadingRateStrength, 1.5f);
    EXPECT_TRUE(back == s);
    s.graphics.shadingRate = "fast please";
    s.graphics.shadingRateStrength = 9.0f;
    s.sanitize();
    EXPECT_EQ(s.graphics.shadingRate, "game");
    EXPECT_FLOAT_EQ(s.graphics.shadingRateStrength, 2.0f);
}

TEST(ShadingRate, SeeThroughAndBlendedDrawsStayFullRate) {
    // G148: coarse tiles on glass, smoke, fades and the see-through stencil showed as 8x8 blocks on AMD.
    khy::rhi::GraphicsPipelineDesc opaque;
    EXPECT_FALSE(khy::rhi::needsFullRate(opaque)) << "opaque draws follow the rate image";
    khy::rhi::GraphicsPipelineDesc d = opaque;
    d.blendEnable = true;
    EXPECT_TRUE(khy::rhi::needsFullRate(d));
    d = opaque;
    d.stencilTestEnable = true;
    EXPECT_TRUE(khy::rhi::needsFullRate(d));
    d = opaque;
    d.fullRateShading = true;
    EXPECT_TRUE(khy::rhi::needsFullRate(d));
}
