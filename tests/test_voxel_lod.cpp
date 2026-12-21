// Transvoxel LOD blocks (khy/VoxelLod.h, docs/PROCEDURAL_WORLDS.md P2): a coarse block that meets a
// finer one must close the surface with no crack, and face the same way as the rest.
#include "khy/VoxelLod.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <tuple>
#include <vector>

using namespace khy::voxel;

namespace {

Material stone() {
    Material m;
    m.name = "stone";
    m.color = glm::vec3(0.5f);
    return m;
}

// An empty field of `size` metres (cell 0.5) with a ball of stone at `center`.
Field& ball(std::unique_ptr<Field>& keep, glm::vec3 size, glm::vec3 center, float radius) {
    Recipe r;
    r.cell = 0.5f;
    r.hasGround = false;
    r.caves = 0.0f;
    r.overhang = 0.0f;
    r.size = size;
    r.materials = { stone() };
    r.deformAll = true;
    keep = std::make_unique<Field>(r);
    keep->generate();
    Edit e;
    e.op = Edit::Build;
    e.center = center;
    e.radius = radius;
    e.material = 1;
    EXPECT_TRUE(keep->edit(e));
    return *keep;
}

using Key = std::tuple<float, float, float>;
Key key(const glm::vec3& p) { return { p.x, p.y, p.z }; }

// Edges of every triangle, welded by exact position across the meshes: a closed surface uses each
// edge once each way. Returns the edges that don't.
size_t openEdges(const std::vector<ChunkMesh>& meshes) {
    std::map<std::pair<Key, Key>, int> directed;
    for (const ChunkMesh& m : meshes)
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3)
            for (int e = 0; e < 3; ++e) {
                const glm::vec3 a = m.positions[m.indices[t + size_t(e)]], b = m.positions[m.indices[t + size_t((e + 1) % 3)]];
                if (key(a) == key(b)) continue;
                directed[{ key(a), key(b) }]++;
            }
    size_t open = 0;
    for (const auto& [edge, n] : directed) {
        const auto back = directed.find({ edge.second, edge.first });
        if (back == directed.end() || back->second != n) ++open;
    }
    return open;
}

double volume(const std::vector<ChunkMesh>& meshes) {
    double v = 0.0;
    for (const ChunkMesh& m : meshes)
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            const glm::dvec3 a = m.positions[m.indices[t]], b = m.positions[m.indices[t + 1]], c = m.positions[m.indices[t + 2]];
            v += glm::dot(a, glm::cross(b, c)) / 6.0;
        }
    return v;
}

size_t triangles(const std::vector<ChunkMesh>& meshes) {
    size_t n = 0;
    for (const ChunkMesh& m : meshes) n += m.triangles();
    return n;
}

ChunkMesh mesh(const Field& f, glm::ivec3 lo, int lod, int cells, uint8_t finer = 0) {
    LodBlock b;
    b.lo = lo;
    b.lod = lod;
    b.cells = cells;
    b.finerSides = finer;
    ChunkMesh m;
    meshLodBlock(f, b, m);
    return m;
}

} // namespace

TEST(VoxelLod, ACoarseBlockMeetsAFinerOneWithoutACrack) {
    // A ball of stone on the line between a fine block (every point) and a coarse one (every 2nd).
    std::unique_ptr<Field> keep;
    const Field& f = ball(keep, { 32.0f, 16.0f, 16.0f }, { 16.0f, 8.0f, 8.0f }, 5.0f);
    const ChunkMesh fine = mesh(f, { 0, 0, 0 }, 0, 32);
    const ChunkMesh coarse = mesh(f, { 32, 0, 0 }, 1, 16, lodSide(0, 0));
    const ChunkMesh coarseNoSlab = mesh(f, { 32, 0, 0 }, 1, 16, 0);
    EXPECT_GT(fine.triangles(), 100u);
    EXPECT_GT(coarse.triangles(), 50u);
    const size_t open = openEdges({ fine, coarse }), crack = openEdges({ fine, coarseNoSlab });
    std::printf("[ lod ] fine %zu + coarse %zu triangles: %zu open edges with the transition slab, %zu without\n", fine.triangles(),
                coarse.triangles(), open, crack);
    EXPECT_EQ(open, 0u);
    EXPECT_GT(crack, 10u); // the test can see a crack: without the slab there is one
}

TEST(VoxelLod, TwoFinerSidesAndTheCornerCloseToo) {
    // A coarse block with finer blocks on -x and -y, and one more fine block on the diagonal.
    std::unique_ptr<Field> keep;
    const Field& f = ball(keep, { 32.0f, 32.0f, 16.0f }, { 16.0f, 16.0f, 8.0f }, 5.0f);
    const std::vector<ChunkMesh> all = {
        mesh(f, { 0, 0, 0 }, 0, 32),
        mesh(f, { 32, 0, 0 }, 0, 32),
        mesh(f, { 0, 32, 0 }, 0, 32),
        mesh(f, { 32, 32, 0 }, 1, 16, lodSide(0, 0) | lodSide(1, 0)),
    };
    const size_t open = openEdges(all);
    std::printf("[ lod ] 3 fine + 1 coarse with two slabs: %zu triangles, %zu open edges\n", triangles(all), open);
    EXPECT_EQ(open, 0u);
}

TEST(VoxelLod, FacesPointOutAndTheBallKeepsItsVolume) {
    std::unique_ptr<Field> keep;
    const float r = 5.0f;
    const Field& f = ball(keep, { 32.0f, 16.0f, 16.0f }, { 16.0f, 8.0f, 8.0f }, r);
    const std::vector<ChunkMesh> all = { mesh(f, { 0, 0, 0 }, 0, 32), mesh(f, { 32, 0, 0 }, 1, 16, lodSide(0, 0)) };
    const double v = volume(all), ball = 4.0 / 3.0 * 3.14159265 * double(r) * double(r) * double(r);
    size_t agree = 0, total = 0;
    for (const ChunkMesh& m : all)
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            const glm::vec3 a = m.positions[m.indices[t]], b = m.positions[m.indices[t + 1]], c = m.positions[m.indices[t + 2]];
            const glm::vec3 g = glm::cross(b - a, c - a);
            if (glm::length(g) < 1e-8f) continue;
            const glm::vec3 n = m.normals[m.indices[t]] + m.normals[m.indices[t + 1]] + m.normals[m.indices[t + 2]];
            agree += glm::dot(g, n) > 0.0f ? 1 : 0;
            ++total;
        }
    std::printf("[ lod ] volume %.1f m3 (ball %.1f), %zu of %zu triangles face out\n", v, ball, agree, total);
    EXPECT_NEAR(v, ball, 0.08 * ball);
    EXPECT_GE(double(agree), 0.98 * double(total));
}

TEST(VoxelLod, CoarseBlocksAreCheaperAndTheSameEachTime) {
    std::unique_ptr<Field> keep;
    const Field& f = ball(keep, { 32.0f, 16.0f, 16.0f }, { 16.0f, 8.0f, 8.0f }, 6.0f);
    const ChunkMesh fineRight = mesh(f, { 32, 0, 0 }, 0, 32);
    const auto t0 = std::chrono::steady_clock::now();
    const ChunkMesh coarse = mesh(f, { 32, 0, 0 }, 1, 16, lodSide(0, 0));
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const ChunkMesh again = mesh(f, { 32, 0, 0 }, 1, 16, lodSide(0, 0));
    std::printf("[ lod ] the same half at lod 0: %zu triangles, at lod 1: %zu (%.2f ms)\n", fineRight.triangles(), coarse.triangles(), ms);
    EXPECT_LT(double(coarse.triangles()), 0.45 * double(fineRight.triangles()));
    ASSERT_EQ(coarse.positions.size(), again.positions.size());
    EXPECT_EQ(coarse.indices, again.indices);
    for (size_t i = 0; i < coarse.positions.size(); ++i) ASSERT_EQ(key(coarse.positions[i]), key(again.positions[i]));
}
