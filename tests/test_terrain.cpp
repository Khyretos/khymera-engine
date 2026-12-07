#include "khy/Index.h"
#include "khy/Steps.h"
#include "khy/RigidWorld.h"
#include "khy/ScriptTerrain.h"
#include "khy/ScriptVM.h"
#include "khy/Terrain.h"

#include <gtest/gtest.h>
#include <stb_image_write.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using khy::Terrain;
using khy::TerrainChunks;

namespace {

glm::vec3 faceNormal(const std::vector<khy::Vertex>& v, const std::vector<uint32_t>& idx, size_t t) {
    const glm::vec3 a = v[idx[t * 3]].position, b = v[idx[t * 3 + 1]].position, c = v[idx[t * 3 + 2]].position;
    return glm::cross(b - a, c - a);
}

} // namespace

TEST(Terrain, SameSeedSameLandAndItSpansTheHeight) {
    Terrain a(200.0f, 129), b(200.0f, 129), c(200.0f, 129);
    Terrain::Noise n;
    n.seed = 7;
    n.height = 30.0f;
    a.generate(n);
    b.generate(n);
    n.seed = 8;
    c.generate(n);
    EXPECT_EQ(a.heights(), b.heights());
    EXPECT_NE(a.heights(), c.heights());
    const auto [lo, hi] = std::minmax_element(a.heights().begin(), a.heights().end());
    EXPECT_FLOAT_EQ(*lo, 0.0f);
    EXPECT_NEAR(*hi, 30.0f, 1e-3f);
    // Hills, not noise: neighbours are close compared with the whole range.
    float maxStep = 0.0f;
    for (int z = 0; z < 128; ++z)
        for (int x = 0; x < 128; ++x) maxStep = std::max(maxStep, std::abs(a.sample(x + 1, z) - a.sample(x, z)));
    EXPECT_LT(maxStep, 4.0f);
    // Ridged makes different land from the same seed.
    Terrain r(200.0f, 129);
    n.seed = 7;
    n.ridged = true;
    r.generate(n);
    EXPECT_NE(r.heights(), a.heights());
}

// An island with a plain (Terrain::Noise::island, plain): level in the middle at plainHeight,
// mountains beyond, the sea bed (0) past the coast, the same on every run.
TEST(Terrain, AnIslandHasALevelPlainMountainsAndFallsToTheSeaBed) {
    Terrain a(2000.0f, 257), b(2000.0f, 257);
    Terrain::Noise n;
    n.seed = 5;
    n.height = 200.0f;
    n.ridged = true;
    n.island = 0.8f;
    n.plain = 0.2f;
    n.plainHeight = 30.0f;
    a.generate(n);
    b.generate(n);
    EXPECT_EQ(a.heights(), b.heights());
    // The plain: flat at 30 m round the middle (to 0.2 of 1000 m, less the wobble).
    for (const float x : khy::steps<float>(-100.0f, 100.0f, 25.0f))
        for (const float z : khy::steps<float>(-100.0f, 100.0f, 25.0f)) EXPECT_NEAR(a.heightAt(x, z), 30.0f, 0.01f) << x << " " << z;
    // Mountains between the plain and the coast, well over the plain.
    float highest = 0.0f;
    for (const float r : khy::steps<float>(300.0f, 600.0f, 20.0f))
        for (int k = 0; k < 32; ++k) {
            const float ang = float(k) * 0.19635f;
            highest = std::max(highest, a.heightAt(r * std::cos(ang), r * std::sin(ang)));
        }
    EXPECT_GT(highest, 110.0f);
    EXPECT_LE(highest, 230.0f + 1e-3f);
    // Past the coast (0.8 of 1000 m, plus the wobble): the sea bed.
    for (int k = 0; k < 32; ++k) {
        const float ang = float(k) * 0.19635f;
        EXPECT_NEAR(a.heightAt(980.0f * std::cos(ang) * 0.95f, 980.0f * std::sin(ang) * 0.95f), 0.0f, 0.5f) << k;
    }
}

TEST(Terrain, HeightAtFollowsTheCollisionTriangles) {
    Terrain t(8.0f, 9, glm::vec3(0.0f, 2.0f, 0.0f)); // 1 m cells, corner (-4, 2, -4)
    EXPECT_EQ(t.corner(), glm::vec3(-4.0f, 2.0f, -4.0f));
    t.setSample(4, 4, 1.0f); // a spike at the centre
    EXPECT_FLOAT_EQ(t.heightAt(0.0f, 0.0f), 3.0f);
    // In cell (3,3) the diagonal runs (3,3)-(4,4): half way along it is half the spike.
    EXPECT_NEAR(t.heightAt(-0.5f, -0.5f), 2.5f, 1e-5f);
    // Off the diagonal, on the triangle (3,3) (4,3) (4,4): u=0.75, v=0.25 -> 0.25 of the spike.
    EXPECT_NEAR(t.heightAt(-0.25f, -0.75f), 2.25f, 1e-5f);
    // The other triangle (3,3) (3,4) (4,4): u=0.25, v=0.75 -> 0.25 too.
    EXPECT_NEAR(t.heightAt(-0.75f, -0.25f), 2.25f, 1e-5f);
    // Outside: clamped to the edge.
    EXPECT_FLOAT_EQ(t.heightAt(100.0f, 100.0f), 2.0f);
    EXPECT_TRUE(t.contains(3.9f, -3.9f));
    EXPECT_FALSE(t.contains(4.1f, 0.0f));
}

TEST(Terrain, BrushesRaiseSmoothFlattenAndReportWhatTheyChanged) {
    Terrain t(64.0f, 65); // 1 m cells, centred on the origin
    const uint64_t v0 = t.version();
    Terrain::Rect r = t.raise(glm::vec3(0.0f), 5.0f, 3.0f);
    EXPECT_FALSE(r.empty());
    EXPECT_GT(t.version(), v0);
    EXPECT_NEAR(t.heightAt(0.0f, 0.0f), 3.0f, 1e-4f);
    EXPECT_FLOAT_EQ(t.heightAt(5.5f, 0.0f), 0.0f); // nothing past the radius
    EXPECT_GE(r.x0, 32 - 5);
    EXPECT_LE(r.x1, 32 + 5);
    // Lowering is raising by a negative amount.
    t.raise(glm::vec3(0.0f), 5.0f, -1.0f);
    EXPECT_NEAR(t.heightAt(0.0f, 0.0f), 2.0f, 1e-4f);
    // Smoothing takes the peak down and spreads it: the hill gets wider.
    const float shoulder = t.heightAt(6.0f, 0.0f);
    for (int i = 0; i < 20; ++i) t.smooth(glm::vec3(0.0f), 12.0f, 1.0f);
    EXPECT_LT(t.heightAt(0.0f, 0.0f), 1.5f);
    EXPECT_GT(t.heightAt(6.0f, 0.0f), shoulder + 0.05f);
    EXPECT_GE(*std::min_element(t.heights().begin(), t.heights().end()), 0.0f);
    // Flatten makes a level pad round the point.
    t.raise(glm::vec3(10.0f, 0.0f, 10.0f), 8.0f, 4.0f);
    t.flatten(glm::vec3(10.0f, 0.0f, 10.0f), 6.0f, 1.0f);
    for (glm::vec2 p : {glm::vec2(10, 10), glm::vec2(12, 10), glm::vec2(10, 7)}) EXPECT_NEAR(t.heightAt(p.x, p.y), 1.0f, 1e-4f) << p.x << "," << p.y;
    // A brush that misses the terrain changes nothing.
    const uint64_t v1 = t.version();
    EXPECT_TRUE(t.raise(glm::vec3(500.0f, 0.0f, 0.0f), 5.0f, 1.0f).empty());
    EXPECT_EQ(t.version(), v1);
    // Bad numbers are refused.
    EXPECT_TRUE(t.raise(glm::vec3(0.0f), 5.0f, NAN).empty());
    EXPECT_TRUE(t.raise(glm::vec3(0.0f), -1.0f, 1.0f).empty());
}

TEST(Terrain, PaintMovesWeightAndSteepSlopesShowRock) {
    Terrain t(32.0f, 33);
    EXPECT_EQ(t.weights(16, 16)[0], 255);
    t.paint(glm::vec3(0.0f), 4.0f, 2, 1.0f);
    const auto w = t.weights(16, 16);
    EXPECT_EQ(w[2], 255);
    EXPECT_EQ(int(w[0]) + w[1] + w[2] + w[3], 255);
    const auto edge = t.weights(16 + 3, 16); // part way out: a blend that still adds up
    EXPECT_GT(edge[0], 0);
    EXPECT_GT(edge[2], 0);
    EXPECT_EQ(int(edge[0]) + edge[1] + edge[2] + edge[3], 255);
    EXPECT_FALSE(t.paint(glm::vec3(0.0f), 4.0f, 9).x1 >= 0); // no such layer
    // Flat ground is the painted colour (give or take the speckle); a cliff is rock.
    const glm::vec3 flat = t.colorAt(16, 16);
    EXPECT_NEAR(flat.r / t.layers[2].color.r, 1.0f, 0.1f);
    for (int z = 0; z < 33; ++z)
        for (int x = 24; x < 33; ++x) t.setSample(x, z, float(x - 24) * 3.0f); // 72 degrees
    const glm::vec3 cliff = t.colorAt(28, 5);
    EXPECT_NEAR(cliff.r / t.layers[1].color.r, 1.0f, 0.1f);
    EXPECT_NEAR(cliff.g / t.layers[1].color.g, 1.0f, 0.1f);
    EXPECT_GT(t.slopeAt(28.0f - 16.0f, 5.0f - 16.0f), 60.0f);
}

TEST(Terrain, MeshFacesUpMatchesHeightsAndSkirtsFaceOut) {
    Terrain t(16.0f, 17);
    Terrain::Noise n;
    n.height = 4.0f;
    t.generate(n);
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    t.buildMesh(0, 0, 16, 16, 1, 0.0f, v, idx);
    ASSERT_EQ(v.size(), 17u * 17u);
    ASSERT_EQ(idx.size(), 16u * 16u * 6u);
    for (size_t i = 0; i < idx.size() / 3; ++i) EXPECT_GT(faceNormal(v, idx, i).y, 0.0f) << "triangle " << i;
    for (const khy::Vertex& p : v) {
        EXPECT_NEAR(p.position.y, t.heightAt(p.position.x, p.position.z), 1e-4f);
        EXPECT_GT(p.normal.y, 0.0f);
        EXPECT_EQ(p.uv, glm::vec2(0.0f));
    }
    // Every 4th sample: 5 x 5 vertices; plus skirts that face away from the middle.
    v.clear();
    idx.clear();
    t.buildMesh(0, 0, 16, 16, 4, 2.0f, v, idx);
    EXPECT_EQ(v.size(), 25u + 4u * 5u);
    const glm::vec3 mid = t.centre();
    for (size_t i = 32; i < idx.size() / 3; ++i) { // after the 16 quads of the top
        const glm::vec3 a = v[idx[i * 3]].position, b = v[idx[i * 3 + 1]].position, c = v[idx[i * 3 + 2]].position;
        const glm::vec3 centre = (a + b + c) / 3.0f;
        glm::vec3 out = centre - mid;
        out.y = 0.0f;
        EXPECT_GT(glm::dot(faceNormal(v, idx, i), out), 0.0f) << "skirt triangle " << i;
    }
    // A step that doesn't divide the chunk is halved until it does.
    v.clear();
    idx.clear();
    t.buildMesh(0, 0, 6, 6, 4, 0.0f, v, idx);
    EXPECT_EQ(v.size(), 16u); // step 2: 4 x 4
}

// Far chunks are drawn every 2nd, 4th or 8th sample: what stands on them
// has to stand on that coarser surface, or it floats over hollows.
TEST(Terrain, DrawnHeightIsTheCoarseMeshesOwnSurface) {
    Terrain t(64.0f, 65);
    Terrain::Noise n;
    n.height = 12.0f;
    n.feature = 10.0f; // rough: the coarse mesh is well off the true ground
    t.generate(n);
    for (int step : { 1, 2, 4, 8 }) {
        std::vector<khy::Vertex> v;
        std::vector<uint32_t> idx;
        t.buildMesh(16, 32, 32, 32, step, 0.0f, v, idx);
        ASSERT_EQ(t.meshStep(16, 32, 32, 32, step), step);
        float worst = 0.0f;
        // Every triangle: points inside it are at the drawn height.
        for (size_t tri = 0; tri < idx.size() / 3; ++tri) {
            const glm::vec3 a = v[idx[tri * 3]].position, b = v[idx[tri * 3 + 1]].position, c = v[idx[tri * 3 + 2]].position;
            for (glm::vec3 w : { glm::vec3(0.2f, 0.3f, 0.5f), glm::vec3(0.6f, 0.2f, 0.2f), glm::vec3(0.1f, 0.1f, 0.8f) }) {
                const glm::vec3 p = a * w.x + b * w.y + c * w.z;
                EXPECT_NEAR(t.drawnHeightAt(p.x, p.z, 16, 32, step), p.y, 1e-3f) << "step " << step << " triangle " << tri;
                worst = std::max(worst, std::fabs(t.heightAt(p.x, p.z) - p.y));
            }
        }
        if (step == 1) {
            EXPECT_LT(worst, 1e-3f);
        } else if (step == 8) {
            EXPECT_GT(worst, 0.3f); // the reason for drawnHeightAt
        }
    }
    // A piece that doesn't divide is drawn finer; meshStep says so.
    EXPECT_EQ(t.meshStep(0, 0, 6, 6, 4), 2);
}

TEST(Terrain, LoadsAGreyscaleImage) {
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "khy_terrain_test.png";
    // A left-to-right ramp, black to white.
    std::vector<uint8_t> px(size_t{64} * 64);
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 64; ++x) px[khy::toIndex(y * 64 + x)] = uint8_t(x * 255 / 63);
    ASSERT_TRUE(stbi_write_png(file.string().c_str(), 64, 64, 1, px.data(), 64));
    Terrain t(100.0f, 33);
    std::string err;
    ASSERT_TRUE(t.loadImage(file, 20.0f, &err)) << err;
    EXPECT_NEAR(t.sample(0, 10), 0.0f, 1e-3f);
    EXPECT_NEAR(t.sample(32, 10), 20.0f, 1e-3f);
    EXPECT_NEAR(t.sample(16, 10), 10.0f, 0.2f);
    std::filesystem::remove(file);
    EXPECT_FALSE(t.loadImage(file, 20.0f, &err));
    EXPECT_NE(err.find("khy_terrain_test.png"), std::string::npos);
}

TEST(Terrain, ChunksGetCoarserWithDistanceAndRebuildWhereTouched) {
    Terrain t(256.0f, 257); // 1 m cells, 8 x 8 chunks of 32
    TerrainChunks chunks(t, 32, 40.0f);
    ASSERT_EQ(chunks.chunks().size(), 64u);
    const glm::vec3 camera(-120.0f, 5.0f, -120.0f); // over the first chunk
    EXPECT_EQ(chunks.stepFor(chunks.chunks()[0], camera), 1);
    EXPECT_EQ(chunks.stepFor(chunks.chunks()[63], camera), 8);
    // Everything wants building at first, nearest first, within the budget.
    std::vector<size_t> todo = chunks.update(camera, 10);
    ASSERT_EQ(todo.size(), 10u);
    EXPECT_EQ(todo[0], 0u);
    // Build them all; then nothing is left.
    for (int round = 0; round < 10; ++round)
        for (size_t i : chunks.update(camera, 64)) chunks.built(i, chunks.stepFor(chunks.chunks()[i], camera));
    EXPECT_TRUE(chunks.update(camera, 64).empty());
    // A brush near chunk 9 (x 32..64, z 32..64) dirties it and the neighbours its rim reaches.
    const Terrain::Rect r = t.raise(glm::vec3(-128.0f + 33.0f, 0.0f, -128.0f + 48.0f), 3.0f, 1.0f);
    chunks.touch(r);
    todo = chunks.update(camera, 64);
    EXPECT_NE(std::find(todo.begin(), todo.end(), size_t(9)), todo.end());
    EXPECT_NE(std::find(todo.begin(), todo.end(), size_t(8)), todo.end()); // the rim crosses x = 32
    EXPECT_EQ(std::find(todo.begin(), todo.end(), size_t(63)), todo.end());
    // Moving the camera changes which detail chunks want.
    for (size_t i : todo) chunks.built(i, chunks.stepFor(chunks.chunks()[i], camera));
    EXPECT_FALSE(chunks.update(glm::vec3(120.0f, 5.0f, 120.0f), 64).empty());
}

namespace {
std::string lastError(const khy::ScriptVM& vm) { return vm.errors().empty() ? std::string() : vm.errors().back().message; }
} // namespace

TEST(ScriptTerrain, LuaMakesSculptsAndPaintsIt) {
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, nullptr); // no drawing, no collision
    st.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        assert(not terrain.exists())
        assert(terrain.create{ size = 128, resolution = 129, seed = 4, height = 25, pos = Vec(0, -5, 0) })
        local info = terrain.info()
        assert(info.resolution == 129 and info.spacing == 1 and info.owner == "world.lua")
        local y, on = terrain.height(10, 20)
        assert(on and y >= -5 and y <= 20.001, y)
        assert(select(2, terrain.height(500, 0)) == false)
        -- raise, then flatten a pad for a house, then read it back
        local before = terrain.height(Vec(0, 0, 0))
        terrain.raise(Vec(0, 0, 0), 6, 2)
        assert(math.abs(terrain.height(0, 0) - (before + 2)) < 1e-3)
        terrain.flatten(Vec(30, 4, 30), 8)
        assert(math.abs(terrain.height(31, 30) - 4) < 1e-3)
        assert(terrain.ground(Vec(31, 99, 30)).y == terrain.height(31, 30))
        terrain.lower(Vec(30, 0, 30), 3, 1)
        terrain.smooth(Vec(30, 0, 30), 8, 1)
        terrain.paint(Vec(-20, 0, -20), 5, "dirt")
        terrain.paint(Vec(-20, 0, -20), 5, 4, 0.5)
        terrain.layer("snow", { color = Vec(1, 1, 1) })
        assert(terrain.normal(0, 0).y > 0 and terrain.slope(0, 0) < 90)
    )", "world.lua")) << lastError(vm);
    ASSERT_NE(st.terrain(), nullptr);
    EXPECT_EQ(st.terrain()->samples(), 129);
    EXPECT_EQ(st.terrain()->corner(), glm::vec3(-64.0f, -5.0f, -64.0f));
    EXPECT_NEAR(st.terrain()->weights(44, 44)[3], 128, 1); // half way to snow from all-dirt
    EXPECT_EQ(st.terrain()->layers[3].color, glm::vec3(1.0f));
    // Another script may read it but not change it, or make its own.
    ASSERT_TRUE(vm.runString("h = terrain.height(0, 0)", "other.lua")) << lastError(vm);
    EXPECT_FALSE(vm.runString("terrain.raise(Vec(0,0,0), 3, 1)", "other.lua"));
    EXPECT_NE(lastError(vm).find("belongs to world.lua"), std::string::npos) << lastError(vm);
    EXPECT_FALSE(vm.runString("terrain.create{}", "other.lua"));
    EXPECT_FALSE(vm.runString("terrain.paint(Vec(0,0,0), 3, 'lava')", "world.lua"));
    EXPECT_NE(lastError(vm).find("no layer called 'lava'"), std::string::npos) << lastError(vm);
    EXPECT_FALSE(vm.runString("terrain.raise(Vec(0,0,0), 0, 1)", "world.lua"));
    // Unloading the script that made it takes it away.
    st.release("other.lua");
    EXPECT_NE(st.terrain(), nullptr);
    st.release("world.lua");
    EXPECT_EQ(st.terrain(), nullptr);
    EXPECT_FALSE(vm.runString("terrain.height(0, 0)", "other.lua"));
    EXPECT_NE(lastError(vm).find("there is no terrain"), std::string::npos);
    // Too big is clamped to maxSamples; a missing image is nil and why.
    st.maxSamples = 65;
    ASSERT_TRUE(vm.runString(R"(
        local ok, why = terrain.create{ image = "nope.png" }
        assert(ok == nil and why:find("nope.png"), why)
        assert(terrain.create{ resolution = 5000, flat = true })
        assert(terrain.info().resolution == 65)
        assert(terrain.height(3, 3) == 0)
    )", "world.lua")) << lastError(vm);
    EXPECT_FALSE(vm.runString("terrain.create{ image = '../secret.png' }", "world.lua"));
    // No models module here: scatter says so.
    EXPECT_FALSE(vm.runString("terrain.scatter{ model = 1 }", "world.lua"));
    EXPECT_NE(lastError(vm).find("no models module"), std::string::npos) << lastError(vm);
    EXPECT_EQ(st.scatteredCount(), 0u);
}

TEST(Terrain, ScatterFollowsTheRulesAndIsTheSameEveryTime) {
    Terrain t(100.0f, 101); // 1 m cells
    for (int z = 0; z <= 100; ++z)
        for (int x = 70; x <= 100; ++x) t.setSample(x, z, float(x - 70) * 2.0f); // a steep bank past x = 20
    t.paint(glm::vec3(-25.0f, 0.0f, -25.0f), 30.0f, 2); // a dirt patch, solid out to about 16 m
    Terrain::ScatterRule r;
    r.density = 4.0f; // one per 25 m^2
    r.seed = 9;
    const std::vector<Terrain::Placement> a = t.scatter(r), b = t.scatter(r);
    ASSERT_EQ(a.size(), b.size());
    for (size_t i = 0; i < a.size(); ++i) EXPECT_EQ(a[i].position, b[i].position);
    // About density x area, minus the steep bank (30 of 100 m wide).
    EXPECT_GT(a.size(), 230u);
    EXPECT_LT(a.size(), 300u);
    for (const Terrain::Placement& p : a) {
        EXPECT_LT(p.position.x, 21.0f) << "on the steep bank";
        EXPECT_NEAR(p.position.y, t.heightAt(p.position.x, p.position.z), 1e-4f);
        EXPECT_GE(p.scale, r.minScale);
        EXPECT_LE(p.scale, r.maxScale);
        EXPECT_EQ(p.up, glm::vec3(0.0f, 1.0f, 0.0f));
    }
    r.seed = 10;
    EXPECT_NE(t.scatter(r)[0].position, a[0].position);
    // Only on dirt: inside the patch.
    r.layer = 2;
    const auto dirt = t.scatter(r);
    EXPECT_GT(dirt.size(), 20u);
    for (const Terrain::Placement& p : dirt) EXPECT_LT(glm::length(glm::vec2(p.position.x + 25.0f, p.position.z + 25.0f)), 17.0f);
    // A circle, a cap, and leaning with the ground.
    r.layer = -1;
    r.radius = 10.0f;
    r.centre = {0.0f, 0.0f};
    for (const Terrain::Placement& p : t.scatter(r)) EXPECT_LE(glm::length(glm::vec2(p.position.x, p.position.z)), 10.0f);
    r.radius = 0.0f;
    r.keepClear = {glm::vec3(0.0f, 0.0f, 12.0f)};
    for (const Terrain::Placement& p : t.scatter(r)) EXPECT_GE(glm::length(glm::vec2(p.position.x, p.position.z)), 12.0f);
    r.keepClear.clear();
    r.maxCount = 7;
    EXPECT_EQ(t.scatter(r).size(), 7u);
    r.maxCount = 100000;
    r.maxSlope = 90.0f;
    r.alignToSlope = true;
    bool leaned = false;
    for (const Terrain::Placement& p : t.scatter(r))
        if (p.position.x > 24.0f && p.position.x < 48.0f) { // on the bank, away from its edges
            leaned = true;
            EXPECT_LT(p.up.y, 0.6f);
            // The transform stands the thing up along the ground's normal.
            const glm::vec3 up = glm::normalize(glm::vec3(p.transform() * glm::vec4(0, 1, 0, 0)));
            EXPECT_NEAR(glm::dot(up, glm::normalize(p.up)), 1.0f, 1e-3f);
        }
    EXPECT_TRUE(leaned);
}

// A circle only walks the cells round it (task 217b: a meadow on a 4 km island went through the whole land),
// and gives what the whole land's scatter gives inside that circle, in the same order: plain and clumped.
TEST(Terrain, ACircleScatterIsTheWholeLandsScatterInsideIt) {
    Terrain t(400.0f, 101);
    t.paint(glm::vec3(60.0f, 0.0f, -40.0f), 50.0f, 1);
    for (const float clump : {0.0f, 6.0f}) {
        Terrain::ScatterRule r;
        r.density = 30.0f;
        r.seed = 21;
        r.clump = clump;
        r.clumpPull = 0.9f;
        r.maxCount = 1000000;
        r.keepClear = {glm::vec3(50.0f, -30.0f, 8.0f)};
        const std::vector<Terrain::Placement> whole = t.scatter(r);
        r.centre = {55.0f, -35.0f};
        r.radius = 37.0f;
        const std::vector<Terrain::Placement> circle = t.scatter(r);
        std::vector<Terrain::Placement> inside;
        for (const Terrain::Placement& p : whole)
            if (glm::length(glm::vec2(p.position.x, p.position.z) - r.centre) <= r.radius) inside.push_back(p);
        ASSERT_GT(inside.size(), 500u) << "clump " << clump;
        ASSERT_EQ(circle.size(), inside.size()) << "clump " << clump;
        for (size_t i = 0; i < circle.size(); ++i) {
            EXPECT_EQ(circle[i].position, inside[i].position) << "clump " << clump << " #" << i;
            EXPECT_EQ(circle[i].yawDegrees, inside[i].yawDegrees);
            EXPECT_EQ(circle[i].scale, inside[i].scale);
        }
        // A cap counts from the same first one.
        r.maxCount = 50;
        const std::vector<Terrain::Placement> capped = t.scatter(r);
        ASSERT_EQ(capped.size(), 50u);
        for (size_t i = 0; i < capped.size(); ++i) EXPECT_EQ(capped[i].position, inside[i].position);
    }
}

// The moisture rules see is the same whether asked for one sample or painted over the whole land
// (paintBiomes makes the noise once now).
TEST(Terrain, BiomesPaintWithTheMoistureOneSampleSees) {
    khy::Terrain t(300.0f, 129);
    for (int z = 0; z < t.samples(); ++z)
        for (int x = 0; x < t.samples(); ++x) t.setSample(x, z, 20.0f * std::sin(float(x) * 0.11f) * std::cos(float(z) * 0.07f));
    khy::Terrain::Biomes b;
    b.seed = 77;
    b.blend = 0.0f;
    khy::Terrain::Biome wet;
    wet.layer = 1;
    wet.minMoisture = 0.55f;
    b.rules = { wet };
    t.paintBiomes(b);
    int wetCount = 0, dryCount = 0;
    for (int z = 0; z < t.samples(); z += 3)
        for (int x = 0; x < t.samples(); x += 3) {
            const float m = t.moistureAt(x, z, b);
            if (std::abs(m - 0.55f) < 0.002f) continue; // a zero blend still has a 1e-3 soft edge: part weights there
            const bool isWet = m >= 0.55f;
            EXPECT_EQ(t.weights(x, z)[1], isWet ? 255 : 0) << x << "," << z;
            (isWet ? wetCount : dryCount)++;
        }
    EXPECT_GT(wetCount, 20);
    EXPECT_GT(dryCount, 20);
}

// Clumps (Ghost of Tsushima's Voronoi grass clumps) and a minimum spacing between things of one rule.
TEST(Terrain, ScatterGathersIntoClumpsAndKeepsItsSpacing) {
    Terrain t(100.0f, 101);
    Terrain::ScatterRule r;
    r.density = 25.0f; // one per 4 m^2
    r.seed = 3;
    auto meanNearest = [](const std::vector<Terrain::Placement>& ps) {
        double sum = 0.0;
        for (size_t i = 0; i < ps.size(); ++i) {
            float best = 1e30f;
            for (size_t j = 0; j < ps.size(); ++j)
                if (i != j) best = std::min(best, glm::length(glm::vec2(ps[i].position.x - ps[j].position.x, ps[i].position.z - ps[j].position.z)));
            sum += best;
        }
        return sum / double(std::max<size_t>(1, ps.size()));
    };
    const std::vector<Terrain::Placement> even = t.scatter(r);
    r.clump = 8.0f;
    r.clumpPull = 0.8f;
    r.clumpLook = 1.0f;
    const std::vector<Terrain::Placement> clumped = t.scatter(r), again = t.scatter(r);
    ASSERT_EQ(clumped.size(), again.size());
    for (size_t i = 0; i < clumped.size(); ++i) EXPECT_EQ(clumped[i].position, again[i].position); // the same every time
    // Drawn together: neighbours are much closer than on the even grid (about 2 m there).
    EXPECT_LT(meanNearest(clumped), meanNearest(even) * 0.75);
    // clumpLook 1: things close together (one clump) face the same way.
    int pairs = 0, same = 0;
    for (size_t i = 0; i + 1 < clumped.size(); ++i)
        for (size_t j = i + 1; j < std::min(clumped.size(), i + 40); ++j)
            if (glm::length(glm::vec2(clumped[i].position.x - clumped[j].position.x, clumped[i].position.z - clumped[j].position.z)) < 0.5f) {
                ++pairs;
                same += std::abs(clumped[i].yawDegrees - clumped[j].yawDegrees) < 1e-3f;
            }
    ASSERT_GT(pairs, 10);
    EXPECT_GT(same, pairs * 8 / 10);
    // Spacing: no two closer than it.
    r.clump = 0.0f;
    r.spacing = 3.0f;
    const std::vector<Terrain::Placement> spaced = t.scatter(r);
    EXPECT_GT(spaced.size(), 300u);
    EXPECT_LT(spaced.size(), even.size());
    for (size_t i = 0; i < spaced.size(); ++i)
        for (size_t j = i + 1; j < spaced.size(); ++j)
            ASSERT_GE(glm::length(glm::vec2(spaced[i].position.x - spaced[j].position.x, spaced[i].position.z - spaced[j].position.z)), 3.0f);
}

// ENG-F75: a sculpted, painted terrain kept with the level.
TEST(Terrain, SaveAndLoadKeepTheSculptingAndPaint) {
    khy::Terrain t(64.0f, 33, glm::vec3(10.0f, 2.0f, -5.0f));
    khy::Terrain::Noise n;
    n.seed = 7;
    t.generate(n);
    t.raise(glm::vec3(12.0f, 0.0f, -3.0f), 6.0f, 2.5f);
    t.paint(glm::vec3(5.0f, 0.0f, -8.0f), 5.0f, 2);
    t.layers[3].name = "ash";
    t.layers[3].color = glm::vec3(0.2f, 0.2f, 0.21f);
    t.autoRock = false;
    t.rockSlope = 51.0f;
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "khy_test_terrain.kkterrain";
    ASSERT_TRUE(t.save(file));
    std::string error;
    const std::unique_ptr<khy::Terrain> back = khy::Terrain::load(file, &error);
    ASSERT_NE(back, nullptr) << error;
    EXPECT_EQ(back->samples(), t.samples());
    EXPECT_FLOAT_EQ(back->size(), t.size());
    EXPECT_EQ(back->corner(), t.corner());
    EXPECT_EQ(back->heights(), t.heights());
    for (int z = 0; z < t.samples(); z += 4)
        for (int x = 0; x < t.samples(); x += 4) EXPECT_EQ(back->weights(x, z), t.weights(x, z));
    EXPECT_EQ(back->layers[3].name, "ash");
    EXPECT_EQ(back->layers[3].color, t.layers[3].color);
    EXPECT_FALSE(back->autoRock);
    EXPECT_FLOAT_EQ(back->rockSlope, 51.0f);
    EXPECT_FLOAT_EQ(back->heightAt(12.0f, -3.0f), t.heightAt(12.0f, -3.0f));
    // Damaged or wrong files say so instead of loading.
    {
        std::ofstream f(file, std::ios::binary | std::ios::trunc);
        f << "KKTERRN1 short";
    }
    EXPECT_EQ(khy::Terrain::load(file, &error), nullptr);
    EXPECT_NE(error.find("cut short"), std::string::npos) << error;
    std::filesystem::remove(file);
    EXPECT_EQ(khy::Terrain::load(file, &error), nullptr);
}

// ENG-F77: erosion and rivers.
TEST(Terrain, ErosionCutsValleysTheSameWayEveryTime) {
    khy::Terrain a(256.0f, 129), b(256.0f, 129);
    khy::Terrain::Noise n;
    n.seed = 3;
    n.height = 40.0f;
    a.generate(n);
    b.generate(n);
    const std::vector<float> before = a.heights();
    khy::Terrain::Erosion e;
    e.droplets = 20000;
    const khy::Terrain::Rect r = a.erode(e);
    b.erode(e);
    EXPECT_FALSE(r.empty());
    EXPECT_EQ(a.heights(), b.heights()); // deterministic
    float worn = 0.0f, filled = 0.0f;
    for (size_t i = 0; i < before.size(); ++i) {
        ASSERT_TRUE(std::isfinite(a.heights()[i]));
        const float d = a.heights()[i] - before[i];
        if (d < 0.0f) worn -= d;
        else filled += d;
    }
    EXPECT_GT(worn, 1.0f);
    EXPECT_GT(filled, 0.25f * worn); // much of what was worn lands lower down
    EXPECT_LE(*std::max_element(a.heights().begin(), a.heights().end()), *std::max_element(before.begin(), before.end()) + 0.5f);
}

// The outermost samples are not worn: drops never stand on them to fill
// them again, and 120 000 drops dug a 160 m pit at the edge of a ridged map.
TEST(Terrain, ErosionDigsNoPitsAtTheEdge) {
    khy::Terrain t(160.0f, 257);
    khy::Terrain::Noise n;
    n.seed = 7;
    n.height = 30.0f;
    n.ridged = true;
    n.feature = 80.0f;
    t.generate(n);
    const float lowest = *std::min_element(t.heights().begin(), t.heights().end());
    khy::Terrain::Erosion e;
    e.droplets = 120000;
    e.seed = 2;
    t.erode(e);
    EXPECT_GT(*std::min_element(t.heights().begin(), t.heights().end()), lowest - 5.0f);
}

TEST(Terrain, ErosionOnSteepRidgesLeavesNoSpikes) {
    // Ridged mountains 70 m high over 240 m (the biomes demo's alpine valley):
    // drops that ran out of life with a full load used to pile it into the four
    // samples round them, and 40 000 of them left thousands of 1 m spikes.
    khy::Terrain t(240.0f, 257);
    khy::Terrain::Noise n;
    n.seed = 23;
    n.height = 70.0f;
    n.ridged = true;
    n.feature = 120.0f;
    n.roughness = 0.55f;
    t.generate(n);
    auto spikes = [&] {
        int count = 0;
        for (int z = 1; z + 1 < t.samples(); ++z)
            for (int x = 1; x + 1 < t.samples(); ++x) {
                const float around = 0.25f * (t.sample(x + 1, z) + t.sample(x - 1, z) + t.sample(x, z + 1) + t.sample(x, z - 1));
                count += std::abs(t.sample(x, z) - around) > 1.0f;
            }
        return count;
    };
    const int before = spikes();
    khy::Terrain::Erosion e;
    e.seed = 23;
    e.droplets = 40000;
    t.erode(e);
    const int after = spikes();
    // 319 before, 844 after (wear cuts gullies); the old settling left 9156
    EXPECT_LE(after, 3 * before) << "before " << before;
}

TEST(Terrain, ARiverRunsDownhillToTheEdgeInAChannel) {
    // A slope falling towards +x, with a little noise.
    khy::Terrain t(200.0f, 101);
    for (int z = 0; z < t.samples(); ++z)
        for (int x = 0; x < t.samples(); ++x) t.setSample(x, z, 30.0f - 0.25f * float(x) + 0.3f * std::sin(float(z) * 0.7f));
    khy::Terrain::River r;
    r.source = glm::vec3(-80.0f, 0.0f, 0.0f);
    r.width = 6.0f;
    r.depth = 1.5f;
    const float groundAtSource = t.heightAt(-80.0f, 0.0f);
    const std::vector<glm::vec3> path = t.carveRiver(r);
    ASSERT_GT(path.size(), 10u);
    EXPECT_GT(path.back().x, 95.0f); // reached the low edge
    for (size_t i = 1; i < path.size(); ++i) EXPECT_LE(path[i].y, path[i - 1].y + 1e-4f); // never climbs
    // A channel: lower than the banks.
    const glm::vec3 mid = path[path.size() / 2];
    EXPECT_LT(t.heightAt(mid.x, mid.z), t.heightAt(mid.x, mid.z + 12.0f) - 1.0f);
    EXPECT_LT(t.heightAt(-80.0f, 0.0f), groundAtSource - 1.0f);
    const int mx = int(std::lround((mid.x - t.corner().x) / t.spacing())), mz = int(std::lround((mid.z - t.corner().z) / t.spacing()));
    EXPECT_GT(t.weights(mx, mz)[2], 128); // its bed painted dirt
}

TEST(Terrain, ARiverStopsInAHollow) {
    khy::Terrain t(100.0f, 51);
    // A bowl: everything runs to the middle and can't leave.
    for (int z = 0; z < t.samples(); ++z)
        for (int x = 0; x < t.samples(); ++x) {
            const float dx = float(x - 25), dz = float(z - 25);
            t.setSample(x, z, 0.2f * (dx * dx + dz * dz));
        }
    khy::Terrain::River r;
    r.source = glm::vec3(-40.0f, 0.0f, 0.0f);
    const std::vector<glm::vec3> path = t.carveRiver(r);
    ASSERT_FALSE(path.empty());
    EXPECT_NEAR(path.back().x, 0.0f, 6.0f); // ended in the bowl's bottom (a puddle-sized climb allowed): a lake
    EXPECT_TRUE(t.carveRiver({ glm::vec3(500.0f, 0.0f, 0.0f) }).empty()); // off the terrain
}

// ENG-F83: biomes.
TEST(Terrain, AnOpenEndedBiomeBlendsOverTheLandNotOverItsNumbers) {
    // A ramp 0..100 m. {75, 1e9}, as TERRAIN.md writes a snow line, blended
    // over 15 % of a billion metres before: the snow covered the valley floor.
    khy::Terrain t(200.0f, 101);
    for (int z = 0; z < t.samples(); ++z)
        for (int x = 0; x < t.samples(); ++x) t.setSample(x, z, float(x));
    khy::Terrain::Biomes b;
    b.blend = 0.15f;
    khy::Terrain::Biome snow;
    snow.layer = 3;
    snow.minHeight = 75.0f;
    snow.maxHeight = 1e9f;
    b.rules = { snow };
    t.paintBiomes(b);
    EXPECT_EQ(t.weights(90, 50)[3], 255) << "above the line: snow";
    EXPECT_EQ(t.weights(30, 50)[3], 0) << "the valley: none";
    EXPECT_EQ(t.weights(50, 50)[3], 0) << "15 m (15 % of the relief) below the line: none yet";
    EXPECT_GT(t.weights(70, 50)[3], 0) << "just under it: blending in";
    EXPECT_LT(t.weights(70, 50)[3], 255);
}

TEST(Terrain, BiomesPaintByHeightSlopeAndMoisture) {
    khy::Terrain t(200.0f, 101);
    // West half low and flat, east half a steep high ramp.
    for (int z = 0; z < t.samples(); ++z)
        for (int x = 0; x < t.samples(); ++x) t.setSample(x, z, x < 50 ? 1.0f : 1.0f + 4.0f * float(x - 50));
    khy::Terrain::Biomes b;
    b.blend = 0.0f;
    khy::Terrain::Biome snow;
    snow.layer = 3;
    snow.minHeight = 150.0f;
    khy::Terrain::Biome rock;
    rock.layer = 1;
    rock.minSlope = 45.0f;
    khy::Terrain::Biome meadow;
    meadow.layer = 2;
    meadow.maxHeight = 10.0f;
    b.rules = { snow, rock, meadow };
    const khy::Terrain::Rect r = t.paintBiomes(b);
    EXPECT_FALSE(r.empty());
    EXPECT_EQ(t.weights(20, 50)[2], 255); // low and flat: meadow
    EXPECT_EQ(t.weights(70, 50)[1], 255); // steep: rock
    EXPECT_EQ(t.weights(98, 50)[3], 255); // high: snow first (rules in order)
    for (int x = 0; x < t.samples(); x += 7) {
        const auto w = t.weights(x, 30);
        EXPECT_EQ(int(w[0]) + w[1] + w[2] + w[3], 255);
    }
    // Moisture is the same for the same seed, and in 0..1.
    const float m = t.moistureAt(10, 10, b);
    EXPECT_GE(m, 0.0f);
    EXPECT_LE(m, 1.0f);
    EXPECT_EQ(m, t.moistureAt(10, 10, b));
}

// An open range ("snow from 150 m up") blends over a part of the land's
// own height span, not over the open end: with blend 0.2 every sample was snow.
TEST(Terrain, AnOpenRangeBlendsOnlyNearItsEdge) {
    khy::Terrain t(200.0f, 101);
    for (int z = 0; z < t.samples(); ++z)
        for (int x = 0; x < t.samples(); ++x) t.setSample(x, z, 2.0f * float(x)); // 0 .. 200 m, west to east
    khy::Terrain::Biomes b;
    b.blend = 0.2f;
    khy::Terrain::Biome snow;
    snow.layer = 3;
    snow.minHeight = 150.0f; // maxHeight stays open
    b.rules = { snow };
    t.paintBiomes(b);
    EXPECT_EQ(t.weights(10, 50)[3], 0);    // 20 m: far below the snow line
    EXPECT_EQ(t.weights(95, 50)[3], 255);  // 190 m: snow
    EXPECT_GT(t.weights(70, 50)[3], 0);    // 140 m: blending in near the line
    EXPECT_LT(t.weights(70, 50)[3], 255);
}

// ENG-F76: holes and textured layers.
TEST(Terrain, HolesTakeAwayTheTrianglesRoundThemAndSurviveASave) {
    khy::Terrain t(32.0f, 33); // 1 m spacing, corner at (-16, 0, -16)
    EXPECT_EQ(t.holeCount(), 0u);
    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    t.buildMesh(0, 0, 32, 32, 1, 0.0f, v, idx);
    const size_t full = idx.size();
    EXPECT_EQ(full, size_t(32 * 32 * 6));
    // One sample: the six triangles touching it go (Jolt's rule), nothing else.
    t.setHole(10, 10, true);
    EXPECT_EQ(t.holeCount(), 1u);
    EXPECT_TRUE(t.holeSample(10, 10));
    EXPECT_FALSE(t.holeSample(-1, 0));
    v.clear();
    idx.clear();
    t.buildMesh(0, 0, 32, 32, 1, 0.0f, v, idx);
    EXPECT_EQ(idx.size(), full - size_t{6} * 3);
    // isHole agrees with the triangles: on each side of the sample, and not two cells away.
    EXPECT_TRUE(t.isHole(-16.0f + 10.3f, -16.0f + 10.6f));
    EXPECT_TRUE(t.isHole(-16.0f + 9.6f, -16.0f + 9.3f));
    EXPECT_FALSE(t.isHole(-16.0f + 12.5f, -16.0f + 12.5f));
    // A coarse step still draws a holed piece at full detail.
    v.clear();
    idx.clear();
    t.buildMesh(0, 0, 16, 16, 4, 0.0f, v, idx);
    EXPECT_EQ(idx.size(), size_t(16 * 16 * 6 - 18));
    // A brush cuts a round hole and fills it back.
    const khy::Terrain::Rect r = t.hole(glm::vec3(4.0f, 0.0f, 4.0f), 2.5f);
    EXPECT_FALSE(r.empty());
    EXPECT_GT(t.holeCount(), 15u);
    EXPECT_TRUE(t.isHole(4.0f, 4.0f));
    EXPECT_FALSE(t.isHole(9.0f, 4.0f));
    const size_t withBrush = t.holeCount();
    // The collision gets no-collision samples where the holes are.
    const std::vector<float> h = t.collisionHeights();
    EXPECT_EQ(size_t(std::count(h.begin(), h.end(), khy::RigidWorld::kHeightHole)), withBrush);
    // Saved and loaded, with the layers' looks.
    t.layers[2].texture = "textures/ground/mud.png";
    t.layers[2].scale = 2.5f;
    t.layers[2].tint = glm::vec3(0.9f, 0.8f, 0.7f);
    t.layers[2].roughness = 0.4f;
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "khy_test_terrain_holes.kkterrain";
    ASSERT_TRUE(t.save(file));
    std::string error;
    const std::unique_ptr<khy::Terrain> back = khy::Terrain::load(file, &error);
    ASSERT_NE(back, nullptr) << error;
    EXPECT_EQ(back->holeCount(), withBrush);
    EXPECT_TRUE(back->holeSample(10, 10));
    EXPECT_TRUE(back->isHole(4.0f, 4.0f));
    EXPECT_EQ(back->layers[2].texture, "textures/ground/mud.png");
    EXPECT_FLOAT_EQ(back->layers[2].scale, 2.5f);
    EXPECT_EQ(back->layers[2].tint, glm::vec3(0.9f, 0.8f, 0.7f));
    EXPECT_FLOAT_EQ(back->layers[2].roughness, 0.4f);
    std::filesystem::remove(file);
    EXPECT_FALSE(t.hole(glm::vec3(4.0f, 0.0f, 4.0f), 2.5f, false).empty());
    EXPECT_EQ(t.holeCount(), 1u);
}

TEST(Terrain, FilesFromBeforeHolesStillLoad) {
    // A version 1 file, written the way the first .kkterrain writer did.
    const int32_t n = 9;
    const float size = 8.0f, rockSlope = 40.0f;
    const glm::vec3 corner(-4.0f, 1.0f, -4.0f);
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "khy_test_terrain_v1.kkterrain";
    {
        std::ofstream f(file, std::ios::binary);
        auto put = [&](const void* p, size_t bytes) { f.write(static_cast<const char*>(p), std::streamsize(bytes)); };
        put("KKTERRN1", 8);
        put(&n, 4);
        put(&size, 4);
        put(&corner, 12);
        const uint8_t rock = 1;
        put(&rock, 1);
        put(&rockSlope, 4);
        for (int i = 0; i < 4; ++i) {
            const uint8_t len = 4;
            put(&len, 1);
            put("land", 4);
            const glm::vec3 c(0.1f * float(i));
            put(&c, 12);
        }
        const std::vector<float> heights(size_t(n * n), 2.0f);
        put(heights.data(), heights.size() * 4);
        const std::vector<uint8_t> weights(size_t(n * n) * 4, 0);
        put(weights.data(), weights.size());
    }
    std::string error;
    const std::unique_ptr<khy::Terrain> t = khy::Terrain::load(file, &error);
    std::filesystem::remove(file);
    ASSERT_NE(t, nullptr) << error;
    EXPECT_EQ(t->samples(), 9);
    EXPECT_FLOAT_EQ(t->heightAt(0.0f, 0.0f), 3.0f);
    EXPECT_EQ(t->holeCount(), 0u);
    EXPECT_TRUE(t->layers[0].texture.empty());
    EXPECT_FLOAT_EQ(t->layers[0].scale, 4.0f);
}

TEST(Terrain, TheControlMapHoldsWhatIsShownWithSlopeRock) {
    khy::Terrain t(64.0f, 65);
    t.paint(glm::vec3(-20.0f, 0.0f, -20.0f), 6.0f, 2); // dirt
    t.raise(glm::vec3(20.0f, 0.0f, 20.0f), 5.0f, 30.0f); // a steep spike: rock
    const std::vector<uint8_t> m = t.controlMap();
    ASSERT_EQ(m.size(), size_t(65 * 65 * 4));
    auto at = [&](int x, int z) { return &m[(size_t(z) * 65 + size_t(x)) * 4]; };
    for (int z = 0; z < 65; z += 3)
        for (int x = 0; x < 65; x += 3) {
            const uint8_t* p = at(x, z);
            EXPECT_NEAR(int(p[0]) + p[1] + p[2] + p[3], 255, 3) << x << "," << z;
        }
    EXPECT_EQ(at(12, 12)[2], 255); // painted dirt, flat
    EXPECT_EQ(at(0, 64)[0], 255);  // untouched grass
    // On the spike's flank the rock layer shows, though nothing was painted there.
    int rocky = 0;
    for (int z = 46; z <= 58; ++z)
        for (int x = 46; x <= 58; ++x) rocky += at(x, z)[1] > 200;
    EXPECT_GT(rocky, 20);
    t.autoRock = false;
    EXPECT_EQ(t.controlMap()[(size_t(52) * 65 + 49) * 4 + 1], 0);
}

TEST(Terrain, GroundPatternsRepeatSeamlesslyAndKeepTheirColour) {
    const glm::vec3 green(0.2f, 0.32f, 0.1f);
    for (const char* kind : {"grass", "rock", "dirt", "sand", "snow", "moss"}) {
        const int n = 128;
        const std::vector<uint8_t> a = khy::terrainGroundPattern(kind, green, n, 3);
        ASSERT_EQ(a.size(), size_t(n * n * 4)) << kind;
        EXPECT_EQ(a, khy::terrainGroundPattern(kind, green, n, 3)) << kind; // the same every time
        EXPECT_NE(a, khy::terrainGroundPattern(kind, green, n, 4)) << kind; // another seed differs
        // Seamless: the jump across the wrap is no bigger than between neighbours inside.
        auto px = [&](int x, int y, int c) { return float(a[(size_t(y) * size_t(n) + size_t(x)) * 4 + size_t(c)]); };
        float inside = 0.0f, insideY = 0.0f, wrap = 0.0f, wrapY = 0.0f;
        for (int y = 0; y < n; ++y)
            for (int c = 0; c < 4; ++c) {
                inside += std::abs(px(n / 2, y, c) - px(n / 2 - 1, y, c));
                insideY += std::abs(px(y, n / 2, c) - px(y, n / 2 - 1, c));
                wrap += std::abs(px(0, y, c) - px(n - 1, y, c));
                wrapY += std::abs(px(y, 0, c) - px(y, n - 1, c));
            }
        EXPECT_LT(wrap, inside * 1.6f + float(n)) << kind;
        EXPECT_LT(wrapY, insideY * 1.6f + float(n)) << kind;
        // The average stays near the layer's colour (it's detail, not a new colour).
        glm::vec3 mean(0.0f);
        for (int i = 0; i < n * n; ++i) mean += glm::vec3(a[size_t(i) * 4], a[size_t(i) * 4 + 1], a[size_t(i) * 4 + 2]) / 255.0f;
        mean /= float(n * n);
        EXPECT_LT(glm::length(mean - green), 0.12f) << kind << " " << mean.x << "," << mean.y << "," << mean.z;
        // Green stays green.
        EXPECT_GT(mean.y, mean.x) << kind;
        EXPECT_GT(mean.y, mean.z) << kind;
    }
}

TEST(ScriptTerrain, LuaCutsHolesAndTexturesLayers) {
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, nullptr);
    st.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        assert(terrain.create{ size = 64, resolution = 65, flat = true,
                               layers = { nil, nil, { name = "mud", texture = "textures/mud.png", scale = 3, roughness = 0.3 } } })
        assert(terrain.hole(Vec(10, 0, 10), 3) > 20)
        assert(terrain.isHole(10, 10) and terrain.isHole(Vec(11, 0, 9)))
        assert(not terrain.isHole(-10, -10))
        assert(terrain.info().holes > 20)
        assert(terrain.hole(Vec(10, 0, 10), 3, false) == 0)
        assert(not terrain.isHole(10, 10))
        terrain.layer(1, { texture = "textures/grass.png", scale = 2, tint = Vec(1, 0.9, 0.8) })
        terrain.layer("mud", { texture = false })
        terrain.look{ heightBlend = 0.8, triplanar = false, detiling = 0.2 }
    )", "world.lua")) << lastError(vm);
    const khy::Terrain& t = *st.terrain();
    EXPECT_EQ(t.layers[2].name, "mud");
    EXPECT_TRUE(t.layers[2].texture.empty());
    EXPECT_FLOAT_EQ(t.layers[2].scale, 3.0f);
    EXPECT_FLOAT_EQ(t.layers[2].roughness, 0.3f);
    EXPECT_EQ(t.layers[0].texture, "textures/grass.png");
    EXPECT_FLOAT_EQ(t.layers[0].scale, 2.0f);
    EXPECT_EQ(t.layers[0].tint, glm::vec3(1.0f, 0.9f, 0.8f));
    EXPECT_FALSE(vm.runString("terrain.layer(1, { texture = '../x.png' })", "world.lua"));
    EXPECT_NE(lastError(vm).find("relative path"), std::string::npos) << lastError(vm);
    EXPECT_FALSE(vm.runString("terrain.layer(1, { scale = 0 })", "world.lua"));
    EXPECT_FALSE(vm.runString("terrain.hole(Vec(0,0,0), 2)", "other.lua"));
}

// Water on the land (ENG-F87): markWater makes the ground under a river wet and its
// bank wet up to `bank` metres above it, nothing past that; things are not scattered
// on wet ground unless the rule allows it (reeds); the mesh carries it in uv.y.
TEST(Terrain, WaterMarksTheGroundWetAndKeepsScatterOffIt) {
    khy::Terrain t(64.0f, 65);
    t.fill(0.0f);
    // A channel 2 m deep along x = 0, banks rising 1 m per metre on each side (one sample a metre).
    for (const float x : khy::steps<float>(-32.0f, 32.0f, 1.0f)) {
        const float h = std::min(std::abs(x), 4.0f) - 2.0f; // -2 in the middle, 2 from 4 m out
        for (const float z : khy::steps<float>(-32.0f, 32.0f, 1.0f)) t.flatten(glm::vec3(x, 0.0f, z), 0.5f, h, 1.0f);
    }
    ASSERT_NEAR(t.heightAt(0.0f, 0.0f), -2.0f, 1e-3f);
    ASSERT_NEAR(t.heightAt(3.0f, 0.0f), 1.0f, 1e-3f);
    EXPECT_FALSE(t.anyWet());
    EXPECT_EQ(t.wetAt(0.0f, 0.0f), 0.0f);
    // Water at 0 along the channel (within 6 m of x = 0).
    const khy::Terrain::Rect r = t.markWater(glm::vec2(-32.0f), glm::vec2(32.0f), 1.0f, [](const glm::vec2& xz, float& out) {
        if (std::abs(xz.x) > 6.0f) return false;
        out = 0.0f;
        return true;
    });
    EXPECT_FALSE(r.empty());
    EXPECT_TRUE(t.anyWet());
    EXPECT_NEAR(t.wetAt(0.0f, 0.0f), 1.0f, 1e-3f);                  // under the water
    const float bank = t.wetAt(2.5f, 0.0f);                         // 0.5 m above it
    EXPECT_GT(bank, 0.2f);
    EXPECT_LT(bank, 0.9f);
    EXPECT_EQ(t.wetAt(5.0f, 0.0f), 0.0f);                           // 2 m above it: dry
    EXPECT_EQ(t.wetAt(20.0f, 0.0f), 0.0f);                          // far: dry
    // A second, lower water never dries what is wet.
    t.markWater(glm::vec2(-32.0f), glm::vec2(32.0f), 1.0f, [](const glm::vec2&, float& out) {
        out = -5.0f;
        return true;
    });
    EXPECT_NEAR(t.wetAt(0.0f, 0.0f), 1.0f, 1e-3f);

    khy::Terrain::ScatterRule rule;
    rule.density = 400.0f; // dense: every metre or so
    rule.maxSlope = 90.0f;
    rule.seed = 7;
    const std::vector<khy::Terrain::Placement> dry = t.scatter(rule);
    ASSERT_FALSE(dry.empty());
    for (const khy::Terrain::Placement& p : dry) EXPECT_LE(t.wetAt(p.position.x, p.position.z), rule.maxWet);
    bool inChannel = false;
    for (const khy::Terrain::Placement& p : dry) inChannel = inChannel || std::abs(p.position.x) < 1.5f;
    EXPECT_FALSE(inChannel);
    rule.maxWet = 1.0f; // reeds: anywhere
    bool reedInChannel = false;
    for (const khy::Terrain::Placement& p : t.scatter(rule)) reedInChannel = reedInChannel || std::abs(p.position.x) < 1.5f;
    EXPECT_TRUE(reedInChannel);

    std::vector<khy::Vertex> v;
    std::vector<uint32_t> idx;
    t.buildMesh(0, 0, 64, 64, 1, 0.0f, v, idx);
    float wettest = 0.0f, driest = 1.0f;
    for (const khy::Vertex& x : v) {
        wettest = std::max(wettest, x.uv.y);
        driest = std::min(driest, x.uv.y);
    }
    EXPECT_NEAR(wettest, 1.0f, 1e-3f);
    EXPECT_EQ(driest, 0.0f);
}

// 163 P2: a voxel world that owns the ground cuts the terrain under it and puts back only what it took.
TEST(Terrain, CutAreaTakesOnlyGroundAndFillPutsBackOnlyThat) {
    khy::Terrain t(32.0f, 33); // 1 m spacing, corner at (-16, 0, -16)
    t.setHole(16, 16, true);   // a hole a script made at (0, 0)
    std::vector<uint32_t> taken;
    const khy::Terrain::Rect r = t.cutArea(glm::vec2(-3.0f), glm::vec2(3.0f), 0.0f, taken);
    EXPECT_EQ(taken.size(), size_t(7 * 7 - 1)); // the box's samples, not the one that was a hole already
    EXPECT_EQ(t.holeCount(), size_t(7 * 7));
    // The triangles round the box's samples changed: one sample further each way.
    EXPECT_EQ(r.x0, 12);
    EXPECT_EQ(r.x1, 20);
    EXPECT_FALSE(t.holeSample(12, 16));
    EXPECT_TRUE(t.holeSample(13, 16));
    // Cutting it again takes nothing.
    std::vector<uint32_t> again;
    EXPECT_TRUE(t.cutArea(glm::vec2(-3.0f), glm::vec2(3.0f), 0.0f, again).empty());
    EXPECT_TRUE(again.empty());
    // Back: the script's hole stays.
    EXPECT_FALSE(t.fillSamples(taken).empty());
    EXPECT_EQ(t.holeCount(), 1u);
    EXPECT_TRUE(t.holeSample(16, 16));
    // A circle round the box's middle: samples within the radius only.
    std::vector<uint32_t> round;
    t.cutArea(glm::vec2(-8.0f), glm::vec2(8.0f), 2.0f, round);
    EXPECT_EQ(round.size(), size_t(13 - 1)); // 13 samples within 2 m of (0, 0), less the old hole
    t.fillSamples(round);
    EXPECT_EQ(t.holeCount(), 1u);
}
