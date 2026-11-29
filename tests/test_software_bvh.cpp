#include "khy/SoftwareBvh.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

// ENG-F86: the CPU side of software ray tracing. The CPU twins of the
// shader loops must answer exactly as a brute-force test of every triangle.

using namespace khy;

namespace {

bool bruteOccluded(const std::vector<glm::vec3>& p, const std::vector<uint32_t>& idx, const glm::vec3& o, const glm::vec3& d, float tMax) {
    for (size_t i = 0; i + 2 < idx.size(); i += 3) {
        const glm::vec3 a = p[idx[i]], e1 = p[idx[i + 1]] - a, e2 = p[idx[i + 2]] - a;
        const glm::vec3 h = glm::cross(d, e2);
        const float det = glm::dot(e1, h);
        if (std::abs(det) < 1e-12f) continue;
        const glm::vec3 s = o - a;
        const float u = glm::dot(s, h) / det;
        if (u < 0.0f || u > 1.0f) continue;
        const glm::vec3 q = glm::cross(s, e1);
        const float v = glm::dot(d, q) / det;
        if (v < 0.0f || u + v > 1.0f) continue;
        const float t = glm::dot(e2, q) / det;
        if (t > 0.0f && t < tMax) return true;
    }
    return false;
}

struct Soup {
    std::vector<glm::vec3> p;
    std::vector<uint32_t> idx;
};

// `n` small triangles scattered through a 20 m cube.
Soup soup(uint32_t n, uint32_t seed) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> pos(-10.0f, 10.0f), off(-1.0f, 1.0f);
    Soup s;
    for (uint32_t i = 0; i < n; ++i) {
        const glm::vec3 c(pos(rng), pos(rng), pos(rng));
        for (int k = 0; k < 3; ++k) {
            s.idx.push_back(static_cast<uint32_t>(s.p.size()));
            s.p.push_back(c + glm::vec3(off(rng), off(rng), off(rng)));
        }
    }
    return s;
}

// A ray's answer near a triangle's edge can differ between two exact-looking
// tests by a float's rounding: count those apart rather than fail on them.
struct Score {
    int agree = 0, disagree = 0, hits = 0;
};

template <typename F>
Score compare(const Soup& s, F&& occluded, uint32_t rays, uint32_t seed, bool axisAligned) {
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> pos(-12.0f, 12.0f), dir(-1.0f, 1.0f);
    Score score;
    for (uint32_t i = 0; i < rays; ++i) {
        const glm::vec3 o(pos(rng), pos(rng), pos(rng));
        glm::vec3 d(dir(rng), dir(rng), dir(rng));
        if (axisAligned) {
            const int axis = static_cast<int>(i % 3);
            d = glm::vec3(0.0f);
            d[axis] = (i / 3) % 2 ? 1.0f : -1.0f;
        }
        if (glm::length(d) < 1e-3f) continue;
        d = glm::normalize(d);
        const float tMax = 30.0f;
        const bool want = bruteOccluded(s.p, s.idx, o, d, tMax);
        const bool got = occluded(o, d, tMax);
        score.hits += want;
        (want == got ? score.agree : score.disagree)++;
    }
    return score;
}

} // namespace

TEST(SoftwareBvh, CompressedBvhAnswersAsEveryTriangleDoes) {
    const Soup s = soup(800, 7);
    const CompressedBvh bvh = buildCompressedBvh(s.p, s.idx);
    ASSERT_FALSE(bvh.nodes.empty());
    EXPECT_EQ(bvh.nodes.size() % 5, 0u);
    EXPECT_EQ(bvh.tris.size(), 800u * 4u); // every triangle once, 4 vec4 each
    const Score any = compare(s, [&](const glm::vec3& o, const glm::vec3& d, float t) { return compressedBvhOccluded(bvh, o, d, t); }, 4000, 11, false);
    EXPECT_GT(any.hits, 500); // the test means something: plenty of rays are blocked
    EXPECT_LE(any.disagree, 2) << "agree " << any.agree;
    // Rays along an axis (the sun at noon): the reciprocal of 0 must not make the box test NaN.
    const Score axis = compare(s, [&](const glm::vec3& o, const glm::vec3& d, float t) { return compressedBvhOccluded(bvh, o, d, t); }, 3000, 12, true);
    EXPECT_GT(axis.hits, 100);
    EXPECT_LE(axis.disagree, 2) << "agree " << axis.agree;
    std::printf("compressed BVH: %d of %d rays disagree with every triangle (%d blocked); along axes %d of %d\n", any.disagree,
                any.agree + any.disagree, any.hits, axis.disagree, axis.agree + axis.disagree);
}

TEST(SoftwareBvh, SmallMeshesAndOddInput) {
    // One triangle, a floor of two, a box of twelve: tinybvh's 8-wide layout needs an inner root, which small meshes still get.
    const std::vector<glm::vec3> tri = { { -1, 0, -1 }, { 1, 0, -1 }, { 0, 0, 1 } };
    const CompressedBvh one = buildCompressedBvh(tri, { 0, 1, 2 });
    EXPECT_TRUE(compressedBvhOccluded(one, { 0, -1, 0 }, { 0, 1, 0 }, 5.0f));
    EXPECT_FALSE(compressedBvhOccluded(one, { 0, -1, 0 }, { 0, -1, 0 }, 5.0f));
    EXPECT_FALSE(compressedBvhOccluded(one, { 0, -1, 0 }, { 0, 1, 0 }, 0.5f)); // too short
    EXPECT_FALSE(compressedBvhOccluded(one, { 5, -1, 0 }, { 0, 1, 0 }, 5.0f)); // beside it
    const std::vector<glm::vec3> quad = { { -10, 0, -10 }, { 10, 0, -10 }, { -10, 0, 10 }, { 10, 0, 10 } };
    const CompressedBvh floor = buildCompressedBvh(quad, { 0, 2, 1, 1, 2, 3 });
    EXPECT_TRUE(compressedBvhOccluded(floor, { 3, -2, 4 }, glm::normalize(glm::vec3(0.1f, 1, 0.2f)), 10.0f));
    // Flat triangles, indices past the end and NaN corners are left out; nothing left is an empty tree that blocks nothing.
    const std::vector<glm::vec3> bad = { { 0, 0, 0 }, { 1, 0, 0 }, { 2, 0, 0 }, { NAN, 0, 0 } };
    const CompressedBvh none = buildCompressedBvh(bad, { 0, 1, 2, 0, 1, 3, 0, 1, 9 });
    EXPECT_TRUE(none.nodes.empty());
    EXPECT_FALSE(compressedBvhOccluded(none, { 0, -1, 0 }, { 0, 1, 0 }, 5.0f));
}

TEST(SoftwareBvh, RefitFollowsTheVerticesWhereverTheyMove) {
    Soup s = soup(400, 21);
    RefitBvh bvh = buildRefitBvh(s.p, s.idx);
    ASSERT_GE(bvh.levels.size(), 3u);
    EXPECT_EQ(bvh.levels.front(), 0u);
    EXPECT_EQ(bvh.order.front(), 0u); // the root
    EXPECT_EQ(bvh.prims.size(), 400u);
    const Score before = compare(s, [&](const glm::vec3& o, const glm::vec3& d, float t) { return refitBvhOccluded(bvh, s.p, s.idx, o, d, t); }, 3000, 5, false);
    EXPECT_GT(before.hits, 200);
    EXPECT_EQ(before.disagree, 0);
    // A new pose: every triangle moved and turned. Without a refit the boxes no longer hold them...
    std::mt19937 rng(3);
    std::uniform_real_distribution<float> off(-3.0f, 3.0f);
    for (size_t t = 0; t < s.idx.size(); t += 3) {
        const glm::vec3 shift(off(rng), off(rng), off(rng));
        for (int k = 0; k < 3; ++k) s.p[s.idx[t + static_cast<size_t>(k)]] = s.p[s.idx[t + static_cast<size_t>(k)]] * 0.9f + shift;
    }
    const Score stale = compare(s, [&](const glm::vec3& o, const glm::vec3& d, float t) { return refitBvhOccluded(bvh, s.p, s.idx, o, d, t); }, 3000, 6, false);
    EXPECT_GT(stale.disagree, 20);
    // ...after one they do again, exactly.
    refitBvh(bvh, s.p, s.idx);
    const Score after = compare(s, [&](const glm::vec3& o, const glm::vec3& d, float t) { return refitBvhOccluded(bvh, s.p, s.idx, o, d, t); }, 3000, 6, false);
    EXPECT_EQ(after.disagree, 0);
    for (const glm::vec3& p : s.p) {
        EXPECT_TRUE(glm::all(glm::greaterThanEqual(p, bvh.lo)) && glm::all(glm::lessThanEqual(p, bvh.hi)));
    }
}

TEST(SoftwareBvh, RoomToGrowSpreadsOutAndTakesNewTrianglesOnARefit) {
    // A mesh of 300 triangles in buffers with room for 600: the rest empty triangles (index 0 three times),
    // as khy::DynamicMeshRenderer leaves them. They must not pile into one leaf...
    Soup s = soup(600, 33);
    Soup now = s;
    std::fill(now.idx.begin() + std::ptrdiff_t{300} * 3, now.idx.end(), 0u);
    RefitBvh bvh = buildRefitBvh(now.p, now.idx);
    ASSERT_EQ(bvh.prims.size(), 600u);
    uint32_t biggest = 0;
    for (size_t n = 0; n * 2 + 1 < bvh.nodes.size(); ++n) {
        uint32_t count;
        std::memcpy(&count, &bvh.nodes[n * 2 + 1].w, sizeof(count));
        biggest = std::max(biggest, count);
    }
    EXPECT_LE(biggest, 16u);
    // ...nor stretch the boxes to vertex 0 on a refit: the tree answers as every real triangle does.
    refitBvh(bvh, now.p, now.idx);
    Score a = compare(now, [&](const glm::vec3& o, const glm::vec3& d, float t) { return refitBvhOccluded(bvh, now.p, now.idx, o, d, t); }, 3000, 7, false);
    EXPECT_EQ(a.disagree, 0);
    EXPECT_GT(a.hits, 100);
    // The mesh grows into the room (the same buffers, more triangles): a refit, no rebuild, finds them all.
    now.idx = s.idx;
    refitBvh(bvh, now.p, now.idx);
    Score b = compare(now, [&](const glm::vec3& o, const glm::vec3& d, float t) { return refitBvhOccluded(bvh, now.p, now.idx, o, d, t); }, 3000, 8, false);
    EXPECT_EQ(b.disagree, 0);
    EXPECT_GT(b.hits, a.hits);
}

TEST(SoftwareBvh, SunGridListsEveryInstanceASunRayCanMeet) {
    // 300 boxes round a camera, a low sun: every box a ray from a point towards the sun passes through must be among its candidates.
    std::mt19937 rng(9);
    std::uniform_real_distribution<float> pos(-300.0f, 300.0f), height(0.0f, 40.0f), size(0.5f, 12.0f);
    std::vector<std::pair<glm::vec3, glm::vec3>> boxes;
    for (int i = 0; i < 300; ++i) {
        const glm::vec3 c(pos(rng), height(rng), pos(rng)), h(size(rng), size(rng), size(rng));
        boxes.push_back({ c - h, c + h });
    }
    boxes.push_back({ glm::vec3(-2000, -5, -2000), glm::vec3(2000, 0, 2000) }); // the ground: in every cell, so in the big list
    const glm::vec3 sun = glm::normalize(glm::vec3(0.6f, 0.35f, -0.4f));
    const SunGrid grid = buildSunGrid(boxes, sun, glm::vec3(10, 0, -20), 400.0f, 64);
    EXPECT_EQ(grid.everywhereCount, 1u);
    EXPECT_EQ(grid.entries[grid.everywhereFirst], 300u);
    std::vector<uint32_t> got;
    int checked = 0;
    for (int i = 0; i < 2000; ++i) {
        const glm::vec3 p(pos(rng), height(rng) * 0.5f, pos(rng));
        sunGridCandidates(grid, p, got);
        for (uint32_t b = 0; b < boxes.size(); ++b) {
            // The slab test of the sun ray against box b.
            const glm::vec3 rd(1.0f / sun.x, 1.0f / sun.y, 1.0f / sun.z);
            const glm::vec3 a = (boxes[b].first - p) * rd, c = (boxes[b].second - p) * rd;
            const glm::vec3 lo = glm::min(a, c), hi = glm::max(a, c);
            const float t0 = std::max({ lo.x, lo.y, lo.z, 0.0f }), t1 = std::min({ hi.x, hi.y, hi.z, 1000.0f });
            if (t0 > t1) continue;
            ++checked;
            EXPECT_NE(std::find(got.begin(), got.end(), b), got.end()) << "box " << b << " missing for point " << i;
        }
    }
    EXPECT_GT(checked, 200); // the test means something: many points have boxes above them
    // A cell lists only what is near its column: far fewer than all 300.
    sunGridCandidates(grid, glm::vec3(10, 0, -20), got);
    EXPECT_LT(got.size(), 40u);
}

TEST(SoftwareBvh, SunStraightOverheadStillHasAFrame) {
    glm::vec3 u, v, s;
    sunAxes({ 0, 1, 0 }, u, v, s);
    EXPECT_NEAR(glm::dot(u, s), 0.0f, 1e-6f);
    EXPECT_NEAR(glm::dot(v, s), 0.0f, 1e-6f);
    EXPECT_NEAR(glm::dot(u, v), 0.0f, 1e-6f);
    EXPECT_NEAR(glm::length(u), 1.0f, 1e-6f);
    EXPECT_NEAR(glm::length(v), 1.0f, 1e-6f);
}
