// The probe bake's triangle BVH (kke/TriangleBvh.h) against testing every triangle.

#include "kke/TriangleBvh.h"

#include <gtest/gtest.h>

#include <cmath>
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
    kke::TriangleBvh bvh;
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
        const kke::TriangleBvh::Hit h = bvh.intersect(o, d, 1e8f);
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
    kke::TriangleBvh bvh;
    bvh.build({});
    EXPECT_FALSE(bvh.intersect(glm::vec3(0.0f), glm::vec3(0, 0, 1), 100.0f).hit);
}
