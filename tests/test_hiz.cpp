// PF7: the depth pyramid GPU occlusion uses (khy/HiZ.h, the CPU copy of hiz_build.comp and gpu_cull.comp's test).
#include "khy/HiZ.h"

#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace {

TEST(HiZ, EachLevelHoldsTheFarthestOfWhatItCovers) {
    // 7 x 5: odd both ways, so the last row and column fold three in.
    std::vector<float> depth(7 * 5);
    for (size_t i = 0; i < depth.size(); ++i) depth[i] = float(i) / float(depth.size());
    const khy::HiZPyramid p = khy::HiZPyramid::build(depth, 7, 5);
    ASSERT_EQ(p.sizes.back(), glm::uvec2(1, 1));
    EXPECT_EQ(p.sizes[1], glm::uvec2(3, 2));
    EXPECT_FLOAT_EQ(p.at(1, 0, 0), depth[1 * 7 + 1]);
    EXPECT_FLOAT_EQ(p.at(1, 2, 1), depth[4 * 7 + 6]) << "the last texel takes the odd row and column";
    EXPECT_FLOAT_EQ(p.at(static_cast<uint32_t>(p.sizes.size() - 1), 0, 0), *std::max_element(depth.begin(), depth.end()));
}

// Random walls in front of the camera, random boxes: a box the pyramid calls hidden must be behind the depth
// at every pixel its rectangle touches (and a pixel more each way), so skipping it never changes the picture.
TEST(HiZ, AHiddenBoxIsBehindEveryPixelItCovers) {
    constexpr uint32_t W = 160, H = 90;
    const glm::mat4 proj = glm::perspective(glm::radians(60.0f), float(W) / float(H), 0.1f, 300.0f);
    const glm::mat4 view = glm::lookAt(glm::vec3(0.0f, 2.0f, 0.0f), glm::vec3(0.0f, 2.0f, -10.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 vulkan = proj;
    vulkan[1][1] *= -1.0f; // Vulkan's y down, as the engine's
    // glm's perspective is OpenGL depth (-1..1): to 0..1.
    const glm::mat4 depth01 = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 0.5f)) * glm::scale(glm::mat4(1.0f), glm::vec3(1.0f, 1.0f, 0.5f));
    const glm::mat4 viewProj = depth01 * vulkan * view;
    std::mt19937 rng(21);
    std::uniform_real_distribution<float> u(0.0f, 1.0f);
    std::vector<float> depth(size_t(W) * H, 1.0f);
    // Screen-space walls at random depths (what the occluders' pass would leave).
    for (int k = 0; k < 14; ++k) {
        const uint32_t x0 = uint32_t(u(rng) * W), y0 = uint32_t(u(rng) * H);
        const uint32_t x1 = std::min(W, x0 + 10 + uint32_t(u(rng) * 70)), y1 = std::min(H, y0 + 8 + uint32_t(u(rng) * 50));
        const float d = 0.90f + 0.09f * u(rng);
        for (uint32_t y = y0; y < y1; ++y)
            for (uint32_t x = x0; x < x1; ++x) depth[size_t(y) * W + x] = std::min(depth[size_t(y) * W + x], d);
    }
    const khy::HiZPyramid p = khy::HiZPyramid::build(depth, W, H);
    int hidden = 0, shown = 0;
    for (int b = 0; b < 4000; ++b) {
        const glm::vec3 c(-60.0f + 120.0f * u(rng), -10.0f + 30.0f * u(rng), -2.0f - 200.0f * u(rng));
        const glm::vec3 half = glm::vec3(0.2f + 4.0f * u(rng), 0.2f + 4.0f * u(rng), 0.2f + 4.0f * u(rng));
        const glm::vec3 lo = c - half, hi = c + half;
        if (!p.occluded(viewProj, lo, hi)) {
            ++shown;
            continue;
        }
        ++hidden;
        // The box's own rectangle and nearest depth, as exactly as the corners give them.
        glm::vec2 mn(1e9f), mx(-1e9f);
        float nearest = 1.0f;
        for (int k = 0; k < 8; ++k) {
            const glm::vec4 q = viewProj * glm::vec4((k & 1) ? hi.x : lo.x, (k & 2) ? hi.y : lo.y, (k & 4) ? hi.z : lo.z, 1.0f);
            ASSERT_GT(q.w, 0.0f);
            const glm::vec3 n = glm::vec3(q) / q.w;
            mn = glm::min(mn, glm::vec2(n));
            mx = glm::max(mx, glm::vec2(n));
            nearest = std::min(nearest, n.z);
        }
        const int x0 = std::max(0, int(std::floor((mn.x * 0.5f + 0.5f) * W)) - 1), x1 = std::min(int(W) - 1, int(std::floor((mx.x * 0.5f + 0.5f) * W)) + 1);
        const int y0 = std::max(0, int(std::floor((mn.y * 0.5f + 0.5f) * H)) - 1), y1 = std::min(int(H) - 1, int(std::floor((mx.y * 0.5f + 0.5f) * H)) + 1);
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x) ASSERT_LT(depth[size_t(y) * W + uint32_t(x)], nearest) << "box " << b << " shows at " << x << "," << y;
    }
    EXPECT_GT(hidden, 100) << "the walls should hide a good share";
    EXPECT_GT(shown, 100);
}

TEST(HiZ, ABoxReachingTheCameraIsNeverHidden) {
    std::vector<float> depth(64 * 64, 0.0f); // everything right at the near plane
    const khy::HiZPyramid p = khy::HiZPyramid::build(depth, 64, 64);
    const glm::mat4 viewProj = glm::perspective(glm::radians(60.0f), 1.0f, 0.1f, 100.0f);
    EXPECT_FALSE(p.occluded(viewProj, glm::vec3(-1.0f, -1.0f, -5.0f), glm::vec3(1.0f, 1.0f, 1.0f))) << "behind and in front of the camera";
}

} // namespace
