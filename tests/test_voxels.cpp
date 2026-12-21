// The voxel field and its meshers (khy/VoxelField.h, khy/Isosurface.h,
// docs/VOXELS.md, task 164): watertight meshes, chunks that meet bit for
// bit, the same seed giving the same world, edits that replay, edits kept
// to the deformable zones, and what a 0.25 m cell costs next to 0.5 m.
#include "khy/Isosurface.h"
#include "khy/TaskPool.h"
#include "khy/VoxelField.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <tuple>

using namespace khy;
using namespace khy::voxel;

namespace {

Material mat(const char* name, glm::vec3 color, bool sharp = false) {
    Material m;
    m.name = name;
    m.color = color;
    m.sharp = sharp;
    return m;
}

Recipe hill(float cell = 0.5f, uint64_t seed = 7) {
    Recipe r;
    r.cell = cell;
    r.seed = seed;
    r.size = { 30.0f, 30.0f, 30.0f };
    r.groundY = 7.0f;
    r.hills = 3.0f;
    r.caves = 0.7f;
    r.caveDepth = 1.5f;
    r.overhang = 0.5f;
    r.materials = { mat("grass", { 0.2f, 0.5f, 0.1f }), mat("dirt", { 0.4f, 0.3f, 0.2f }), mat("stone", { 0.5f, 0.5f, 0.5f }, true) };
    r.deformAll = true;
    return r;
}

std::vector<ChunkMesh> meshAll(const Field& f, Mesher m) {
    std::vector<ChunkMesh> out(f.chunkCount());
    ChunkInput in;
    MeshOptions o;
    o.mesher = m;
    for (size_t i = 0; i < f.chunkCount(); ++i) {
        if (!f.chunkHasSurface(int(i))) continue;
        gatherChunk(f, int(i), in);
        meshChunk(in, o, out[i]);
    }
    return out;
}

using Key = std::tuple<float, float, float>;
Key key(const glm::vec3& p) { return { p.x, p.y, p.z }; }

// Every edge of every triangle, welded by exact position across all chunks.
// A closed surface has each undirected edge used exactly twice, once each
// way. Edges on the field's open sides (the surface stops there) are let off.
void expectWatertight(const Field& f, const std::vector<ChunkMesh>& meshes, bool allowSides) {
    std::map<std::pair<Key, Key>, int> directed;
    size_t tris = 0;
    for (const ChunkMesh& m : meshes)
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            ++tris;
            for (int e = 0; e < 3; ++e) {
                const glm::vec3 a = m.positions[m.indices[t + size_t(e)]], b = m.positions[m.indices[t + size_t((e + 1) % 3)]];
                if (key(a) == key(b)) continue; // a collapsed edge (a degenerate triangle)
                directed[{ key(a), key(b) }]++;
            }
        }
    ASSERT_GT(tris, 100u);
    const glm::vec3 lo = f.origin(), hi = f.origin() + glm::vec3(f.points() - 1) * f.cell();
    auto onSide = [&](Key k) {
        const glm::vec3 p(std::get<0>(k), std::get<1>(k), std::get<2>(k));
        const float e = f.cell() * 1.01f;
        return p.x < lo.x + e || p.z < lo.z + e || p.x > hi.x - e || p.z > hi.z - e || p.y < lo.y + e || p.y > hi.y - e;
    };
    size_t open = 0;
    for (const auto& [edge, n] : directed) {
        const auto back = directed.find({ edge.second, edge.first });
        const int m = back == directed.end() ? 0 : back->second;
        if (n == m) continue;
        if (allowSides && onSide(edge.first) && onSide(edge.second)) continue;
        ++open;
    }
    EXPECT_EQ(open, 0u) << "edges without a matching opposite edge, of " << directed.size();
}

} // namespace

TEST(Voxels, MarchingCubesTableIsComplete) {
    const auto& t = marchingCubesTable();
    ASSERT_EQ(t.size(), 256u);
    EXPECT_TRUE(t[0].empty());
    EXPECT_TRUE(t[255].empty());
    for (int c = 1; c < 255; ++c) {
        EXPECT_FALSE(t[size_t(c)].empty()) << c;
        EXPECT_EQ(t[size_t(c)].size() % 3, 0u);
        // Every triangle's edges are edges the surface crosses in this case.
        for (uint8_t e : t[size_t(c)]) {
            int a = 0, b = 0;
            edgeCorners(e, a, b);
            EXPECT_NE((c >> a) & 1, (c >> b) & 1) << "case " << c << " edge " << int(e);
        }
    }
    EXPECT_EQ(t[1].size(), 3u);  // one corner: one triangle
    EXPECT_EQ(t[3].size(), 6u);  // one edge: a quad
    EXPECT_EQ(t[15].size(), 6u); // one face: a quad
}

TEST(Voxels, SameSeedSameWorldOtherSeedOther) {
    TaskPool pool(4);
    Field a(hill()), b(hill()), c(hill(0.5f, 8));
    a.generate(&pool);
    b.generate(nullptr);
    c.generate(&pool);
    EXPECT_EQ(a.hash(), b.hash()); // threads or not
    EXPECT_NE(a.hash(), c.hash());
    // Uniform chunks keep no samples.
    EXPECT_LT(a.mixedChunks(), a.chunkCount());
}

TEST(Voxels, EveryMesherIsWatertight) {
    TaskPool pool(4);
    Field f(hill());
    f.generate(&pool);
    for (Mesher m : { Mesher::Smooth, Mesher::Sharp, Mesher::Nets }) {
        SCOPED_TRACE(mesherName(m));
        expectWatertight(f, meshAll(f, m), true);
    }
}

// Greedy quads meet in T-junctions (a big quad's side against two small ones), so an edge test
// doesn't fit them; instead the quads' area must be exactly every solid face that has air beside it.
TEST(Voxels, BlocksCoverEveryOpenFaceOnce) {
    Field f(hill());
    f.generate();
    double area = 0.0;
    for (const ChunkMesh& m : meshAll(f, Mesher::Blocks))
        for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
            const glm::vec3 a = m.positions[m.indices[t]], b = m.positions[m.indices[t + 1]], c = m.positions[m.indices[t + 2]];
            area += 0.5 * double(glm::length(glm::cross(b - a, c - a)));
        }
    size_t faces = 0;
    const glm::ivec3 n = f.points();
    for (int z = 0; z < n.z; ++z)
        for (int y = 0; y < n.y; ++y)
            for (int x = 0; x < n.x; ++x) {
                const glm::ivec3 p(x, y, z);
                if (!f.at(p).solid()) continue;
                for (int k = 0; k < 6; ++k) {
                    glm::ivec3 q = p;
                    q[k / 2] += (k & 1) ? 1 : -1;
                    if (q[k / 2] < 0 || q[k / 2] >= n[k / 2]) continue; // the open sides
                    faces += f.at(q).solid() ? 0 : 1;
                }
            }
    const double want = double(faces) * double(f.cell() * f.cell());
    EXPECT_NEAR(area, want, want * 1e-5);
}

TEST(Voxels, ChunksMeetBitForBit) {
    // A sphere of solid across a chunk corner: every vertex on a chunk side is made by both chunks alike.
    Recipe r;
    r.cell = 0.5f;
    r.hasGround = false;
    r.size = { 40.0f, 40.0f, 40.0f };
    r.materials = { mat("stone", { 0.5f, 0.5f, 0.5f }, true) };
    r.blocks.push_back({ glm::vec3(10.0f), glm::vec3(22.0f), 1, false });
    r.deformAll = true;
    Field f(r);
    f.generate();
    Edit e;
    e.op = Edit::Build;
    e.center = glm::vec3(16.0f);
    e.radius = 6.3f;
    e.material = 1;
    ASSERT_TRUE(f.edit(e));
    for (Mesher m : { Mesher::Smooth, Mesher::Sharp, Mesher::Nets }) {
        SCOPED_TRACE(mesherName(m));
        const auto meshes = meshAll(f, m);
        size_t chunksWithTris = 0;
        for (const ChunkMesh& cm : meshes) chunksWithTris += cm.triangles() ? 1 : 0;
        EXPECT_GE(chunksWithTris, 8u); // the shape spans the 2x2x2 chunks round (16, 16, 16)
        expectWatertight(f, meshes, false); // nothing touches the sides: fully closed
    }
}

TEST(Voxels, DigAndBuildChangeOnlyDeformableZones) {
    Recipe r = hill();
    r.deformAll = false;
    r.deformable.push_back({ glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(10.0f, 14.0f, 10.0f) });
    Field f(r);
    f.generate();
    const uint64_t h0 = f.hash();
    Edit outside;
    outside.center = { 20.0f, 7.0f, 20.0f };
    outside.radius = 2.0f;
    EXPECT_FALSE(f.edit(outside));
    EXPECT_EQ(f.hash(), h0);
    Edit inside = outside;
    inside.center = { 5.0f, 7.0f, 5.0f };
    std::vector<int> dirty;
    EXPECT_TRUE(f.edit(inside, &dirty));
    EXPECT_FALSE(dirty.empty());
    EXPECT_NE(f.hash(), h0);
    // Nothing changed outside the zone (an edit reaching past it is clipped).
    Field g(r);
    g.generate();
    for (int z = 0; z < f.points().z; z += 3)
        for (int y = 0; y < f.points().y; y += 3)
            for (int x = 0; x < f.points().x; x += 3) {
                const glm::ivec3 p(x, y, z);
                if (!f.allowed(f.pointPosition(p))) {
                    ASSERT_EQ(f.at(p), g.at(p));
                }
            }
}

TEST(Voxels, EditsReplayToTheSameField) {
    Field a(hill()), b(hill());
    a.generate();
    b.generate();
    Edit dig;
    dig.center = { 12.0f, 8.0f, 12.0f };
    dig.radius = 2.5f;
    Edit build;
    build.op = Edit::Build;
    build.center = { 18.0f, 10.0f, 9.0f };
    build.radius = 1.5f;
    build.material = 3;
    build.shape = Edit::Cube;
    Edit paint;
    paint.op = Edit::Paint;
    paint.center = { 12.0f, 8.0f, 12.0f };
    paint.radius = 3.5f;
    paint.material = 3;
    Edit smooth;
    smooth.op = Edit::Smooth;
    smooth.center = { 18.0f, 10.0f, 9.0f };
    smooth.radius = 2.0f;
    for (const Edit& e : { dig, build, paint, smooth }) a.edit(e);
    ASSERT_EQ(a.edits().size(), 4u);
    for (const Edit& e : a.edits()) b.edit(e);
    EXPECT_EQ(a.hash(), b.hash());
    // The dug spot is air now; the built cube solid stone.
    EXPECT_GT(a.distance({ 12.0f, 8.0f, 12.0f }), 0.0f);
    EXPECT_LT(a.distance({ 18.0f, 10.0f, 9.0f }), 0.0f);
}

TEST(Voxels, RaycastFindsTheGround) {
    Recipe r = hill();
    r.caves = 0.0f;
    r.overhang = 0.0f;
    r.hills = 0.0f; // flat at 7 m
    Field f(r);
    f.generate();
    Field::Hit hit;
    ASSERT_TRUE(f.raycast({ 15.0f, 13.0f, 15.0f }, { 0.0f, -1.0f, 0.0f }, 20.0f, hit));
    EXPECT_NEAR(hit.position.y, 7.0f, 0.05f);
    EXPECT_GT(hit.normal.y, 0.95f);
    EXPECT_EQ(hit.material, 1); // grass on top
    EXPECT_FALSE(f.raycast({ 15.0f, 13.0f, 15.0f }, { 0.0f, 1.0f, 0.0f }, 20.0f, hit));
}

TEST(Voxels, SharpKeepsTheCornersOfABox) {
    Recipe r;
    r.cell = 0.5f;
    r.hasGround = false;
    r.size = { 12.0f, 12.0f, 12.0f };
    r.materials = { mat("stone", { 0.5f, 0.5f, 0.5f }, true) };
    r.blocks.push_back({ glm::vec3(3.2f), glm::vec3(8.7f), 1, false }); // corners between grid points
    Field f(r);
    f.generate();
    auto nearest = [](const std::vector<ChunkMesh>& ms, const glm::vec3& p) {
        float best = 1e9f;
        for (const ChunkMesh& m : ms)
            for (const glm::vec3& q : m.positions) best = std::min(best, glm::length(q - p));
        return best;
    };
    const glm::vec3 corner(8.7f);
    const float sharp = nearest(meshAll(f, Mesher::Sharp), corner);
    const float smooth = nearest(meshAll(f, Mesher::Smooth), corner);
    const float nets = nearest(meshAll(f, Mesher::Nets), corner);
    std::printf("[voxels] nearest vertex to a box corner: sharp %.3f m, smooth %.3f m, nets %.3f m\n", double(sharp), double(smooth), double(nets));
    // The field keeps distances, not exact normals (they come from its slope, which a corner
    // smears over a cell), so dual contouring gets near the corner rather than onto it: about a
    // third of a cell off (0.19 m at 0.5 m), where marching cubes cuts it off at over half a cell.
    EXPECT_LT(sharp, smooth * 0.8f);
    EXPECT_LT(sharp, 0.5f * 0.45f);
    EXPECT_GT(smooth, 0.2f);
}

// What a 0.25 m cell costs next to 0.5 m on the same hill (docs/VOXELS.md "Cell size"). Not a pass
// or fail on speed: it prints the numbers. Without caves only the chunks the surface passes through
// keep samples, so memory and triangles grow about 4x, not 8x; caves all through the ground make
// most chunks hold samples, and then memory does grow about 8x (printed too).
TEST(Voxels, QuarterMetreCostsAboutFourTimesNotEight) {
    TaskPool pool(4);
    struct Cost { double genMs = 0, meshMs = 0; size_t bytes = 0, tris = 0; };
    auto measure = [&](float cell, bool caves) {
        Cost c;
        Recipe r = hill(cell);
        r.size = { 64.0f, 32.0f, 64.0f };
        r.groundY = 12.0f;
        r.caves = caves ? 0.7f : 0.0f;
        Field f(r);
        c.genMs = f.generate(&pool);
        c.bytes = f.memoryBytes();
        const auto t0 = std::chrono::steady_clock::now();
        for (const ChunkMesh& m : meshAll(f, Mesher::Smooth)) c.tris += m.triangles();
        c.meshMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        return c;
    };
    for (bool caves : { false, true }) {
        const Cost half = measure(0.5f, caves), quarter = measure(0.25f, caves);
        std::printf("[voxels] 64x32x64 m %s, 0.5 m: fill %.1f ms, mesh %.1f ms, %zu KB, %zu triangles\n", caves ? "with caves" : "no caves", half.genMs, half.meshMs, half.bytes / 1024, half.tris);
        std::printf("[voxels] 64x32x64 m %s, 0.25 m: fill %.1f ms, mesh %.1f ms, %zu KB, %zu triangles\n", caves ? "with caves" : "no caves", quarter.genMs, quarter.meshMs, quarter.bytes / 1024, quarter.tris);
        EXPECT_GT(quarter.tris, half.tris * 3);
        EXPECT_LT(quarter.tris, half.tris * 6);
        if (!caves) {
            EXPECT_LT(quarter.bytes, half.bytes * 6);
        }
    }
}
