// The probe bake's triangle BVH (khy/TriangleBvh.h) against testing every triangle.

#include "khy/TriangleBvh.h"
#include "khy/VoxelTets.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <cstdint>
#include <vector>

namespace {

uint32_t rng = 12345u;
float rnd() {
    rng = rng * 1664525u + 1013904223u;
    return float((rng >> 8) & 0xFFFFFFu) / float(0x1000000);
}

} // namespace

TEST(TriangleBvh, FindsTheSameNearestHitAsTestingEveryTriangle) {
    std::vector<glm::vec3> corners;
    for (int i = 0; i < 3000; ++i) {
        const glm::vec3 c(rnd() * 40.0f - 20.0f, rnd() * 40.0f - 20.0f, rnd() * 40.0f - 20.0f);
        for (int k = 0; k < 3; ++k) corners.push_back(c + glm::vec3(rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f) * 2.0f);
    }
    const std::vector<glm::vec3> copy = corners;
    khy::TriangleBvh bvh;
    bvh.build(corners);
    ASSERT_EQ(bvh.triangles(), 3000u);
    int hits = 0;
    for (int r = 0; r < 500; ++r) {
        const glm::vec3 o(rnd() * 60.0f - 30.0f, rnd() * 60.0f - 30.0f, rnd() * 60.0f - 30.0f);
        const glm::vec3 d = glm::normalize(glm::vec3(rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f));
        float best = 1e9f;
        for (size_t t = 0; t < copy.size(); t += 3) {
            const glm::vec3 e1 = copy[t + 1] - copy[t], e2 = copy[t + 2] - copy[t], p = glm::cross(d, e2);
            const float det = glm::dot(e1, p);
            if (std::abs(det) < 1e-12f) continue;
            const glm::vec3 s = o - copy[t];
            const float u = glm::dot(s, p) / det;
            if (u < 0.0f || u > 1.0f) continue;
            const glm::vec3 q = glm::cross(s, e1);
            const float v = glm::dot(d, q) / det;
            if (v < 0.0f || u + v > 1.0f) continue;
            const float dist = glm::dot(e2, q) / det;
            if (dist > 1e-5f && dist < best) best = dist;
        }
        const khy::TriangleBvh::Hit h = bvh.intersect(o, d, 1e8f);
        ASSERT_EQ(h.hit, best < 1e9f) << r;
        if (h.hit) {
            ++hits;
            EXPECT_NEAR(h.distance, best, 1e-3f);
            EXPECT_LE(glm::dot(h.normal, d), 0.0f); // faces the ray's origin
        }
    }
    EXPECT_GT(hits, 50);
}

TEST(TriangleBvh, AnEmptyBvhHitsNothing) {
    khy::TriangleBvh bvh;
    bvh.build({});
    EXPECT_FALSE(bvh.intersect(glm::vec3(0.0f), glm::vec3(0, 0, 1), 100.0f).hit);
}

namespace {
std::vector<glm::vec3> soup(int count, float spread, float size) {
    std::vector<glm::vec3> corners;
    for (int i = 0; i < count; ++i) {
        const glm::vec3 c(rnd() * spread - spread * 0.5f, rnd() * spread - spread * 0.5f, rnd() * spread - spread * 0.5f);
        for (int k = 0; k < 3; ++k) corners.push_back(c + glm::vec3(rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f) * size);
    }
    return corners;
}
} // namespace

// G475: a broken model's piece finds the model triangle its face wears through the tree. It must be the very triangle
// a look at every one finds (lowest score, then lowest number), or the pieces' colours would change.
TEST(TriangleBvh, NearestByScoreIsTheSameAsScoringEveryTriangle) {
    std::vector<glm::vec3> corners = soup(4000, 6.0f, 0.4f);
    // Ties: the same triangle twice (the lower number must win), and triangles with no area (never chosen).
    for (int k = 0; k < 3; ++k) corners.push_back(corners[size_t(k)]);
    for (int k = 0; k < 3; ++k) corners.push_back(glm::vec3(0.1f));
    khy::TriangleBvh bvh;
    bvh.build(corners);
    const uint32_t n = uint32_t(corners.size() / 3);
    for (int q = 0; q < 2000; ++q) {
        const glm::vec3 at = q == 0 ? (corners[0] + corners[1] + corners[2]) / 3.0f
                                    : glm::vec3(rnd() * 8.0f - 4.0f, rnd() * 8.0f - 4.0f, rnd() * 8.0f - 4.0f);
        const glm::vec3 normal = glm::normalize(glm::vec3(rnd() - 0.5f, rnd() - 0.5f, rnd() - 0.5f));
        auto score = [&](uint32_t t) {
            const glm::vec3* p = bvh.corners(t);
            const glm::vec3 nn = glm::cross(p[1] - p[0], p[2] - p[0]);
            const float len = glm::length(nn);
            if (len < 1e-10f) return std::numeric_limits<float>::infinity();
            return glm::distance(at, khy::closestPointOnTriangle(at, p[0], p[1], p[2])) + 0.05f * (1.0f - std::max(0.0f, glm::dot(nn / len, normal)));
        };
        uint32_t want = 0;
        float wantScore = 1e30f;
        for (uint32_t t = 0; t < n; ++t)
            if (const float s = score(t); s < wantScore) {
                wantScore = s;
                want = t;
            }
        ASSERT_EQ(bvh.nearest(at, score, 0u), want) << q;
    }
    // Nothing scores: the `none` answer.
    EXPECT_EQ(bvh.nearest(glm::vec3(0.0f), [](uint32_t) { return std::numeric_limits<float>::infinity(); }, 7u), 7u);
    EXPECT_EQ(khy::TriangleBvh().nearest(glm::vec3(0.0f), [](uint32_t) { return 0.0f; }, 9u), 9u);
}

TEST(TriangleBvh, OverlappingFindsEveryTriangleInTheBoxInOrder) {
    const std::vector<glm::vec3> corners = soup(3000, 10.0f, 0.6f);
    khy::TriangleBvh bvh;
    bvh.build(corners);
    std::vector<uint32_t> got;
    for (int q = 0; q < 300; ++q) {
        const glm::vec3 c(rnd() * 10.0f - 5.0f, rnd() * 10.0f - 5.0f, rnd() * 10.0f - 5.0f);
        const glm::vec3 h(rnd() * 1.5f, rnd() * 1.5f, rnd() * 1.5f);
        const glm::vec3 lo = c - h, hi = c + h;
        std::vector<uint32_t> want;
        for (uint32_t t = 0; t * 3 < corners.size(); ++t) {
            const glm::vec3 &a = corners[t * 3], &b = corners[t * 3 + 1], &d = corners[t * 3 + 2];
            const glm::vec3 tlo = glm::min(a, glm::min(b, d)), thi = glm::max(a, glm::max(b, d));
            if (!glm::any(glm::lessThan(thi, lo)) && !glm::any(glm::greaterThan(tlo, hi))) want.push_back(t);
        }
        bvh.overlapping(lo, hi, got);
        ASSERT_EQ(got, want) << q;
    }
    khy::TriangleBvh().overlapping(glm::vec3(-1.0f), glm::vec3(1.0f), got);
    EXPECT_TRUE(got.empty());
}
