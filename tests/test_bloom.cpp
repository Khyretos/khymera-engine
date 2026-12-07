#include "khy/Bloom.h"
#include "khy/Index.h"

#include <gtest/gtest.h>

#include <cmath>
#include <limits>

// ENG-F10: bloom's halvings and its build back up.

namespace {

khy::BloomImage flat(int w, int h, const glm::vec3& c) {
    khy::BloomImage img;
    img.width = w;
    img.height = h;
    img.light.assign(khy::toIndex(w * h), c);
    return img;
}

} // namespace

TEST(Bloom, LevelsStopBeforeTheImageVanishes) {
    EXPECT_EQ(khy::bloomLevels(1920, 1080, 6), 6u);
    EXPECT_EQ(khy::bloomLevels(16, 16, 6), 3u); // 8, 4, 2
    EXPECT_EQ(khy::bloomLevels(2, 2, 6), 0u);
}

TEST(Bloom, AFlatImageBloomsToItself) {
    // No threshold, normalised: an even light stays exactly that bright.
    const khy::BloomImage out = khy::bloom(flat(64, 48, glm::vec3(0.5f, 1.0f, 2.0f)), {});
    for (const glm::vec3& c : out.light) {
        EXPECT_NEAR(c.x, 0.5f, 1e-4f);
        EXPECT_NEAR(c.z, 2.0f, 1e-4f);
    }
}

TEST(Bloom, ABrightSpotSpreadsEvenlyAndFadesWithDistance) {
    khy::BloomImage img = flat(64, 64, glm::vec3(0.0f));
    for (int y = 30; y < 34; ++y)
        for (int x = 30; x < 34; ++x) img.light[khy::toIndex(y * 64 + x)] = glm::vec3(10.0f);
    const khy::BloomImage out = khy::bloom(img, {});
    ASSERT_EQ(out.width, 32);
    auto at = [&](int x, int y) { return out.light[khy::toIndex(y * 32 + x)].x; };
    EXPECT_GT(at(16, 16), at(20, 16));
    EXPECT_GT(at(20, 16), at(26, 16));
    EXPECT_GT(at(26, 16), 0.0f);                // reaches far
    EXPECT_NEAR(at(20, 16), at(16, 20), 0.02f * at(16, 16) + 1e-4f); // round, not a cross
}

// 7 Dec, Xiaomi (Adreno 730): an infinite pixel (a sun glint past half-float range) became 0 * infinity = NaN in the first halving's
// brightness weighting and spread as a block of black pixels. Whatever the scene holds, bloom must give finite light.
TEST(Bloom, InfiniteAndNaNPixelsNeverMakeNaNOrABlackBlock) {
    khy::BloomImage img = flat(64, 48, glm::vec3(0.2f));
    const float inf = std::numeric_limits<float>::infinity();
    img.light[static_cast<size_t>(20 * 64 + 30)] = glm::vec3(inf);
    img.light[static_cast<size_t>(10 * 64 + 5)] = glm::vec3(std::numeric_limits<float>::quiet_NaN(), 1.0f, inf);
    const khy::BloomImage out = khy::bloom(img, khy::BloomSettings{});
    ASSERT_FALSE(out.light.empty());
    for (const glm::vec3& c : out.light) {
        EXPECT_TRUE(std::isfinite(c.x) && std::isfinite(c.y) && std::isfinite(c.z));
        EXPECT_GE(c.x, 0.0f);
    }
    // Far from both, the flat 0.2 is still there: nothing went black.
    EXPECT_GT(out.light[static_cast<size_t>(20 * out.width + 25)].x, 0.1f); // bloom() answers at half size
}

TEST(Bloom, OneHotPixelCannotFlareIntoABlob) {
    // A single pixel a thousand times brighter than the rest: the first halving weighs it down (Karis).
    khy::BloomImage img = flat(32, 32, glm::vec3(0.1f));
    img.light[static_cast<size_t>(16 * 32 + 16)] = glm::vec3(1000.0f);
    const khy::BloomImage half = khy::bloomDownsample(img, true), plain = khy::bloomDownsample(img, false);
    // Where it is only one of the boxes a pixel averages, its weight sinks: the light it spreads is far less.
    float spread = 0.0f, spreadPlain = 0.0f;
    for (const glm::vec3& c : half.light) spread += c.x;
    for (const glm::vec3& c : plain.light) spreadPlain += c.x;
    EXPECT_LT(spread, spreadPlain * 0.6f);
}
