// The volumetric clouds' noise (kke/CloudNoise.h): tileable Perlin-Worley shape
// and Worley detail, as the shaders sample them with wrapping.

#include "kke/CloudNoise.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <vector>

TEST(CloudNoise, ItWrapsAtEveryFaceSoTheSkyHasNoSeams) {
    for (const glm::vec3 p : { glm::vec3(0.013f, 0.27f, 0.61f), glm::vec3(0.5f, 0.999f, 0.002f), glm::vec3(0.81f, 0.4f, 0.33f) }) {
        for (const glm::vec3 o : { glm::vec3(1, 0, 0), glm::vec3(0, 1, 0), glm::vec3(0, 0, 1), glm::vec3(-1, 2, 1) }) {
            const glm::vec4 a = kke::cloudShapeNoiseAt(p), b = kke::cloudShapeNoiseAt(p + o);
            const glm::vec4 c = kke::cloudDetailNoiseAt(p), d = kke::cloudDetailNoiseAt(p + o);
            for (int i = 0; i < 4; ++i) {
                EXPECT_NEAR(a[i], b[i], 1e-4f);
                EXPECT_NEAR(c[i], d[i], 1e-4f);
            }
        }
    }
    // Across the seam: the last texel and the first are neighbours, not a jump.
    const float last = kke::cloudShapeNoiseAt(glm::vec3(0.9995f, 0.3f, 0.3f)).r, first = kke::cloudShapeNoiseAt(glm::vec3(0.0005f, 0.3f, 0.3f)).r;
    EXPECT_NEAR(last, first, 0.05f);
}

TEST(CloudNoise, TheShapeNoiseHasHeapsAndGaps) {
    const std::vector<uint8_t> shape = kke::makeCloudShapeNoise(16);
    ASSERT_EQ(shape.size(), 16u * 16u * 16u * 4u);
    // Perlin-Worley (r) spreads over most of the range: heaps where it is high, sky where it is low.
    uint8_t lo = 255, hi = 0;
    double sum = 0.0;
    for (size_t i = 0; i < shape.size(); i += 4) {
        lo = std::min(lo, shape[i]);
        hi = std::max(hi, shape[i]);
        sum += shape[i];
    }
    EXPECT_LT(lo, 110);
    EXPECT_GT(hi, 220);
    const double mean = sum / (16.0 * 16.0 * 16.0) / 255.0;
    EXPECT_GT(mean, 0.35);
    EXPECT_LT(mean, 0.85);
    // The same every time (no clock, no random device): the sky looks the same on every machine.
    EXPECT_EQ(kke::makeCloudShapeNoise(16), shape);
    const std::vector<uint8_t> detail = kke::makeCloudDetailNoise(8);
    ASSERT_EQ(detail.size(), 8u * 8u * 8u * 4u);
    EXPECT_EQ(detail[3], 255) << "a = 1";
}
