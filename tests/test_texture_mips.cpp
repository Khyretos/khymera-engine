#include "khy/TextureMips.h"

#include <gtest/gtest.h>
#include <vector>

namespace {

// A w x h RGBA image: white, opaque where `solid` says, alpha 0 elsewhere.
template <typename F>
std::vector<uint8_t> makeImage(uint32_t w, uint32_t h, F solid) {
    std::vector<uint8_t> px(static_cast<size_t>(w) * h * 4, 255);
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) px[(y * w + x) * 4 + 3] = solid(x, y) ? 255 : 0;
    return px;
}

} // namespace

TEST(TextureMips, OpaqueTextureIsNotCutout) {
    auto px = makeImage(4, 4, [](uint32_t, uint32_t) { return true; });
    EXPECT_FALSE(khy::hasTransparentTexels(px.data(), 16));
    EXPECT_FLOAT_EQ(khy::alphaCoverage(px.data(), 16, 0.5f), 1.0f);
}

TEST(TextureMips, DownsampleAveragesColourInLinearLight) {
    // Black/white checker: the linear average is 0.5, which is ~188 in sRGB
    // (averaging the bytes would give 128, visibly too dark).
    std::vector<uint8_t> px = { 0, 0, 0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 0, 0, 0, 255 };
    uint8_t out[4];
    khy::downsampleRgba8Srgb(px.data(), 2, 2, out, 1, 1);
    EXPECT_NEAR(out[0], 188, 1);
    EXPECT_EQ(out[3], 255);
}

// ENG-G03: data maps (normals, roughness, metallic) are numbers, not
// colours: their bytes are averaged as they are, rounding to nearest, and
// an odd edge repeats its last texel like the sRGB filter.
TEST(TextureMips, LinearDownsampleAveragesBytes) {
    std::vector<uint8_t> px = { 0, 10, 128, 255, 255, 20, 128, 0, 255, 30, 128, 255, 0, 41, 129, 0 };
    uint8_t out[4];
    khy::downsampleRgba8Linear(px.data(), 2, 2, out, 1, 1);
    EXPECT_EQ(out[0], 128); // (0 + 255 + 255 + 0 + 2) / 4
    EXPECT_EQ(out[1], 25);  // 101 / 4 = 25.25 rounds to 25
    EXPECT_EQ(out[2], 128);
    EXPECT_EQ(out[3], 128);
    // 3x1 -> 1x1 reads texels 0 and 1 only (2x2 box at the origin, rows clamped).
    std::vector<uint8_t> row = { 0, 0, 0, 0, 100, 100, 100, 100, 200, 200, 200, 200 };
    khy::downsampleRgba8Linear(row.data(), 3, 1, out, 1, 1);
    EXPECT_EQ(out[0], 50);
}

TEST(TextureMips, CoverageKeptDownTheMipChain) {
    // Thin leaf-like stripes: one opaque column in four. A plain box
    // filter halves alpha each level, so after two levels nothing passes
    // a 0.5 alpha test and the foliage disappears.
    const uint32_t n = 64;
    auto base = makeImage(n, n, [](uint32_t x, uint32_t) { return x % 4 == 0; });
    const float baseCoverage = khy::alphaCoverage(base.data(), static_cast<size_t>(n) * n, 0.5f);
    ASSERT_NEAR(baseCoverage, 0.25f, 1e-6f);

    std::vector<uint8_t> plain = base, scaled = base;
    uint32_t w = n;
    for (int level = 0; level < 2; ++level) {
        uint32_t nw = w / 2;
        std::vector<uint8_t> a(static_cast<size_t>(nw) * nw * 4), b(a.size());
        khy::downsampleRgba8Srgb(plain.data(), w, w, a.data(), nw, nw);
        khy::downsampleRgba8Srgb(scaled.data(), w, w, b.data(), nw, nw);
        khy::scaleAlphaToCoverage(b.data(), static_cast<size_t>(nw) * nw, baseCoverage, 0.5f);
        plain.swap(a);
        scaled.swap(b);
        w = nw;
    }
    EXPECT_FLOAT_EQ(khy::alphaCoverage(plain.data(), static_cast<size_t>(w) * w, 0.5f), 0.0f);
    EXPECT_GE(khy::alphaCoverage(scaled.data(), static_cast<size_t>(w) * w, 0.5f), 0.25f);
}

TEST(TextureMips, FullyTransparentLevelStaysTransparent) {
    auto px = makeImage(4, 4, [](uint32_t, uint32_t) { return false; });
    khy::scaleAlphaToCoverage(px.data(), 16, 0.5f, 0.5f);
    EXPECT_FLOAT_EQ(khy::alphaCoverage(px.data(), 16, 0.5f), 0.0f);
}

TEST(TextureMips, TinyMipsOfASparseLeafTextureKeepSomeAlpha) {
    // G109: one opaque texel in 64 x 64 (coverage 0.02 %): every level down to 1 x 1 used to round its target to 0 texels
    // and lose all alpha, so a far crown vanished. Now the smallest levels still pass the 0.5 alpha test.
    auto px = makeImage(64, 64, [](uint32_t x, uint32_t y) { return x == 3 && y == 3; });
    std::vector<uint8_t> chain;
    const uint32_t levels = khy::buildMipChainRgba8(px.data(), 64, 64, true, chain);
    ASSERT_EQ(levels, 7u);
    // The last level (1 x 1) and the one before (2 x 2).
    EXPECT_GE(chain[chain.size() - 1], 128) << "1x1 level";
    size_t at = chain.size() - 4 - 4 * 4;
    int kept = 0;
    for (int i = 0; i < 4; ++i) kept += chain[at + size_t(i) * 4 + 3] >= 128;
    EXPECT_GE(kept, 1) << "2x2 level";
    // A fully transparent texture stays transparent at every level.
    auto empty = makeImage(8, 8, [](uint32_t, uint32_t) { return false; });
    std::vector<uint8_t> chain2;
    khy::buildMipChainRgba8(empty.data(), 8, 8, true, chain2);
    EXPECT_EQ(chain2[chain2.size() - 1], 0);
}
