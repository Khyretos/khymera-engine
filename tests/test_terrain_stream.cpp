// Streamed terrain tiles (ENG-F78): khy::TerrainStream makes tiles on worker threads, they meet without seams,
// and chunk detail follows the camera without the main thread cutting meshes.
#include "TestEnv.h"
#include "khy/Index.h"
#include "khy/TerrainStream.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <map>
#include <set>
#include <thread>

using khy::Terrain;
using khy::TerrainStream;
using khy::TerrainStreamConfig;

namespace {

struct Recorder : TerrainStream::Sink {
    std::set<std::string> in;
    std::map<std::string, size_t> chunks, triangles;
    size_t changes = 0, outs = 0;
    std::thread::id mainThread = std::this_thread::get_id();
    bool offThread = false;
    void tileIn(const std::string& tile, const Terrain&, std::vector<TerrainStream::ChunkMesh>& meshes) override {
        offThread |= std::this_thread::get_id() != mainThread;
        in.insert(tile);
        chunks[tile] = meshes.size();
        for (const auto& m : meshes) triangles[tile] += m.indices.size() / 3;
    }
    void chunkChanged(const std::string&, size_t, TerrainStream::ChunkMesh&) override {
        offThread |= std::this_thread::get_id() != mainThread;
        ++changes;
    }
    void tileOut(const std::string& tile) override {
        in.erase(tile);
        ++outs;
    }
};

TerrainStreamConfig small() {
    TerrainStreamConfig c;
    c.tileSize = 64.0f;
    c.samples = 33;
    c.cells = 16;
    c.noise.seed = 7;
    c.noise.height = 30.0f;
    c.noise.feature = 80.0f;
    c.x0 = c.z0 = -8;
    c.x1 = c.z1 = 7;
    c.stream.loadRadius = 40.0f;
    c.stream.unloadRadius = 60.0f;
    c.stream.requiredRadius = 10.0f;
    c.stream.maxLoading = 4;
    c.stream.maxStartsPerUpdate = 4;
    c.deterministic = true;
    return c;
}

void run(TerrainStream& s, const glm::vec3& at, int frames) {
    s.setFocus("player", at);
    for (int i = 0; i < frames; ++i) s.update(1.0f / 60.0f, at);
}

} // namespace

TEST(TerrainStream, TilesNearTheFocusLoadOnWorkersAndFarOnesGo) {
    Recorder r;
    TerrainStream s(small(), &r);
    run(s, { 10.0f, 0.0f, 10.0f }, 30);
    EXPECT_FALSE(r.offThread);
    EXPECT_TRUE(r.in.count("tile_0_0"));
    EXPECT_TRUE(r.in.count("tile_-1_-1")); // within 40 m of (10, 10)
    EXPECT_FALSE(r.in.count("tile_3_0"));
    EXPECT_EQ(r.chunks["tile_0_0"], 4u); // 32 cells / 16 per chunk, squared
    EXPECT_GT(r.triangles["tile_0_0"], 0u);
    EXPECT_TRUE(s.ready());
    float h = 0.0f;
    EXPECT_TRUE(s.heightAt(10.0f, 10.0f, h));
    EXPECT_FALSE(s.heightAt(500.0f, 10.0f, h)); // not loaded
    // Far away: the first tiles go, the new ones come.
    run(s, { 400.0f, 0.0f, 10.0f }, 60);
    EXPECT_FALSE(r.in.count("tile_0_0"));
    EXPECT_TRUE(r.in.count("tile_6_0"));
    EXPECT_GT(r.outs, 0u);
    EXPECT_EQ(s.tilesLoaded(), r.in.size());
}

TEST(TerrainStream, NeighbouringTilesShareTheirEdgeExactly) {
    const TerrainStreamConfig c = small();
    const auto a = TerrainStream::makeTile(c, 0, 0), b = TerrainStream::makeTile(c, 1, 0), d = TerrainStream::makeTile(c, 0, 1);
    ASSERT_TRUE(a && b && d);
    const int last = a->samples() - 1;
    float lo = 1e9f, hi = -1e9f;
    for (int k = 0; k <= last; ++k) {
        EXPECT_EQ(a->sample(last, k), b->sample(0, k)) << k;
        EXPECT_EQ(a->sample(k, last), d->sample(k, 0)) << k;
        lo = std::min(lo, a->sample(k, k));
        hi = std::max(hi, a->sample(k, k));
    }
    EXPECT_GT(hi - lo, 0.5f); // it is not flat
    // The same height from both sides of the line, and at world positions on it.
    EXPECT_NEAR(a->heightAt(64.0f, 20.0f), b->heightAt(64.0f, 20.0f), 1e-3f);
    // Normals along the shared edge match too (they look past the tile).
    std::vector<khy::Vertex> va, vb;
    std::vector<uint32_t> ia, ib;
    a->buildMesh(0, 0, last, last, 1, 0.0f, va, ia);
    b->buildMesh(0, 0, last, last, 1, 0.0f, vb, ib);
    const int n = last + 1;
    for (int k = 0; k < n; ++k) {
        const khy::Vertex& ea = va[khy::toIndex(k * n + last)];
        const khy::Vertex& eb = vb[khy::toIndex(k * n)];
        EXPECT_NEAR(ea.position.x, eb.position.x, 1e-3f);
        EXPECT_NEAR(ea.position.y, eb.position.y, 1e-4f);
        EXPECT_NEAR(glm::dot(ea.normal, eb.normal), 1.0f, 1e-4f) << k;
    }
}

TEST(TerrainStream, FarFromTheOriginTheGroundIsStillSmooth) {
    // 1000 tiles of 256 m out: the noise wraps its period before it loses float precision.
    TerrainStreamConfig c = small();
    const auto t = TerrainStream::makeTile(c, 4000, -4000);
    ASSERT_TRUE(t);
    float worst = 0.0f;
    for (int x = 1; x < t->samples(); ++x) worst = std::max(worst, std::abs(t->sample(x, 5) - t->sample(x - 1, 5)));
    EXPECT_LT(worst, 3.0f); // 2 m apart: no steps from rounding
    EXPECT_EQ(Terrain::tileNoiseHeight(c.noise, 4000LL * 32 + 3, -4000LL * 32 + 5, t->spacing()), t->sample(3, 5));
}

TEST(TerrainStream, ChunkDetailFollowsTheCameraOnWorkers) {
    Recorder r;
    TerrainStreamConfig c = small();
    c.lodDistance = 8.0f;
    TerrainStream s(c, &r);
    run(s, { 32.0f, 0.0f, 32.0f }, 20);
    ASSERT_TRUE(r.in.count("tile_0_0"));
    const size_t before = r.changes;
    const uint64_t cutBefore = s.chunksCut();
    // The camera moves across the tile: chunks near it get finer, those behind coarser.
    for (int i = 0; i < 20; ++i) s.update(1.0f / 60.0f, { 2.0f, 0.0f, 2.0f });
    EXPECT_GT(r.changes, before);
    EXPECT_GT(s.chunksCut(), cutBefore);
    EXPECT_EQ(s.rebuildsInFlight(), 0u);
}

TEST(TerrainStream, ATileFileWinsOverTheNoise) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_terrain_stream_files";
    std::filesystem::create_directories(dir);
    {
        Terrain flat(64.0f, 33, {});
        flat.fill(5.0f);
        ASSERT_TRUE(flat.save(dir / "t_1_0.kkterrain"));
        Terrain wrong(50.0f, 33, {});
        ASSERT_TRUE(wrong.save(dir / "t_2_0.kkterrain"));
    }
    TerrainStreamConfig c = small();
    c.files = dir / "t_{x}_{z}.kkterrain";
    const auto fromFile = TerrainStream::makeTile(c, 1, 0), fromNoise = TerrainStream::makeTile(c, 0, 0);
    ASSERT_TRUE(fromFile && fromNoise);
    EXPECT_FLOAT_EQ(fromFile->heightAt(80.0f, 10.0f), c.baseHeight + 5.0f); // placed at tile (1, 0)
    EXPECT_NE(fromNoise->sample(3, 3), 5.0f);
    std::string error;
    EXPECT_FALSE(TerrainStream::makeTile(c, 2, 0, &error));
    EXPECT_NE(error.find("across"), std::string::npos) << error;
    std::filesystem::remove_all(dir);
}

TEST(TerrainStream, LeavingBeforeATileIsInCancelsIt) {
    Recorder r;
    TerrainStreamConfig c = small();
    c.settleFrames = 50;
    TerrainStream s(c, &r);
    run(s, { 10.0f, 0.0f, 10.0f }, 3);
    EXPECT_GT(s.tilesLoading(), 0u);
    EXPECT_TRUE(r.in.empty());
    run(s, { 900.0f, 0.0f, 900.0f }, 3); // off the map: nothing wanted
    EXPECT_EQ(s.tilesLoading(), 0u);
    EXPECT_TRUE(r.in.empty());
    EXPECT_GT(s.stats().cancelled, 0u);
}

TEST(TerrainStream, ADeterministicStreamLandsTilesOnTheSameFrames) {
    auto timeline = [] {
        Recorder r;
        TerrainStream s(small(), &r);
        std::vector<size_t> loadedPerFrame;
        s.setFocus("player", { 10.0f, 0.0f, 10.0f });
        for (int i = 0; i < 40; ++i) {
            s.update(1.0f / 60.0f, { 10.0f, 0.0f, 10.0f });
            loadedPerFrame.push_back(r.in.size());
        }
        return loadedPerFrame;
    };
    EXPECT_EQ(timeline(), timeline());
}
