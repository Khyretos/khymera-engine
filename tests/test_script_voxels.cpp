// voxel.* in Lua (khy/ScriptVoxels.h, docs/VOXELS.md, task 164): a world is
// made on the workers, dug and built in, its zones respected, its mesher
// swapped, and it goes away with the script that made it.
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"
#include "khy/ScriptVoxels.h"
#include "khy/Terrain.h"

#include <gtest/gtest.h>

#include <chrono>
#include <cstdio>
#include <thread>
#include <lua.h>

using namespace khy;

namespace {

struct Fixture {
    ScriptVM vm;
    ScriptVoxels voxels{ nullptr, nullptr };
    Fixture() {
        voxels.settings.threads = 2;
        voxels.bind(vm);
        vm.onUnload = [this](const std::string& source) { voxels.release(source); };
    }
    bool run(const std::string& code, const std::string& source = "console") { return vm.runString(code, source); }
    std::string str(const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return v;
    }
    std::string error() const { return vm.errors().empty() ? std::string() : vm.errors().back().message; }
};

const char* kWorld = R"(
w = voxel.create{ name = "test hill", pos = Vec(0, 0, 0), size = Vec(24, 16, 24), cell = 0.5, seed = 4,
  groundY = 8, hills = 1, caves = 0, overhang = 0,
  materials = {
    { name = "grass", color = Vec(0.3, 0.5, 0.2), sound = "impact.dirt", steep = "dirt" },
    { name = "dirt", color = Vec(0.45, 0.33, 0.22), sound = "impact.dirt" },
    { name = "stone", color = Vec(0.5, 0.5, 0.5), sharp = true, sound = "break.stone" },
  },
  deformable = { { min = Vec(0, 0, 0), max = Vec(12, 16, 24) } } }
)";

} // namespace

TEST(ScriptVoxels, CreateDigBuildAndRead) {
    Fixture f;
    ASSERT_TRUE(f.run(std::string(kWorld) + R"(
      before = tostring(voxel.ready(w))
      -- Edits before it is ready wait for it.
      early = tostring(voxel.dig(w, Vec(4, 8, 4), 1.5))
    )")) << f.error();
    EXPECT_EQ(f.str("before"), "false");
    EXPECT_EQ(f.str("early"), "true");
    f.voxels.finish();
    ASSERT_TRUE(f.run(R"(
      ready = tostring(voxel.ready(w))
      local i = voxel.info(w)
      tris = i.triangles
      edits = i.edits
      mesher = i.mesher
      local p, n, m = voxel.ray(w, Vec(8, 15, 8), Vec(0, -1, 0))
      hitY = string.format("%.1f", p.y)
      hitMat = m
      dug = tostring(voxel.distance(w, Vec(4, 8, 4)) > 0)
      -- Outside the zone: refused, with why.
      local ok, why = voxel.dig(w, Vec(20, 8, 20), 1.5)
      outside = tostring(ok) .. " " .. why
      built = tostring(voxel.build(w, Vec(6, 10, 6), 1, "stone", { shape = "cube" }))
      sound = voxel.sound(w, "stone")
      deform = tostring(voxel.deformable(w, Vec(3, 3, 3))) .. tostring(voxel.deformable(w, Vec(20, 3, 3)))
    )")) << f.error();
    EXPECT_EQ(f.str("ready"), "true");
    EXPECT_GT(std::stoi(f.str("tris")), 500);
    EXPECT_EQ(f.str("edits"), "1"); // the early dig was applied once it was ready
    EXPECT_EQ(f.str("mesher"), "smooth");
    EXPECT_NEAR(std::stof(f.str("hitY")), 8.0f, 1.2f);
    EXPECT_EQ(f.str("hitMat"), "grass");
    EXPECT_EQ(f.str("dug"), "true");
    EXPECT_EQ(f.str("outside"), "false not in a deformable zone");
    EXPECT_EQ(f.str("built"), "true");
    EXPECT_EQ(f.str("sound"), "break.stone");
    EXPECT_EQ(f.str("deform"), "truefalse");
    f.voxels.finish();
    ASSERT_TRUE(f.run(R"(
      local p, n, m = voxel.ray(w, Vec(6, 15, 6), Vec(0, -1, 0))
      top = m
    )")) << f.error();
    EXPECT_EQ(f.str("top"), "stone"); // the cube built on the grass
}

TEST(ScriptVoxels, MesherSwapAndRegenerateKeepEdits) {
    Fixture f;
    ASSERT_TRUE(f.run(kWorld)) << f.error();
    f.voxels.finish();
    ASSERT_TRUE(f.run(R"(
      smoothTris = voxel.info(w).triangles
      voxel.dig(w, Vec(4, 8, 4), 2)
      voxel.mesher(w, "blocks")
    )")) << f.error();
    f.voxels.finish();
    ASSERT_TRUE(f.run(R"(
      blocks = voxel.mesher(w)
      blockTris = voxel.info(w).triangles
      voxel.regenerate(w, { cell = 0.25 })
    )")) << f.error();
    f.voxels.finish();
    ASSERT_TRUE(f.run(R"(
      local i = voxel.info(w)
      cell = i.cell
      editsAfter = i.edits
      fineTris = i.triangles
      stillDug = tostring(voxel.distance(w, Vec(4, 8, 4)) > 0)
    )")) << f.error();
    EXPECT_EQ(f.str("blocks"), "blocks");
    EXPECT_GT(std::stoi(f.str("blockTris")), 0);
    EXPECT_EQ(f.str("cell"), "0.25");
    EXPECT_EQ(f.str("editsAfter"), "1"); // replayed at the new cell size
    EXPECT_EQ(f.str("stillDug"), "true");
    EXPECT_GT(std::stoi(f.str("smoothTris")), 0);
    EXPECT_GT(std::stoi(f.str("fineTris")), std::stoi(f.str("blockTris"))); // the same blocks, four times the faces
}

TEST(ScriptVoxels, MistakesSayWhatIsWrong) {
    Fixture f;
    EXPECT_FALSE(f.run(R"(voxel.create{ mesher = "wobbly" })"));
    EXPECT_NE(f.error().find("mesher = 'smooth'"), std::string::npos) << f.error();
    EXPECT_FALSE(f.run(R"(voxel.create{ ground = "terrain" })"));
    EXPECT_NE(f.error().find("no terrain"), std::string::npos) << f.error();
    EXPECT_FALSE(f.run(R"(voxel.create{ size = Vec(4000, 4000, 4000), cell = 0.1 })"));
    EXPECT_NE(f.error().find("bigger cell"), std::string::npos) << f.error();
    ASSERT_TRUE(f.run(kWorld)) << f.error();
    EXPECT_FALSE(f.run(R"(voxel.build(w, Vec(1, 1, 1), 1, "cheese"))"));
    EXPECT_NE(f.error().find("no material 'cheese'"), std::string::npos) << f.error();
    EXPECT_FALSE(f.run(R"(voxel.dig(99, Vec(1, 1, 1), 1))"));
    EXPECT_NE(f.error().find("not a voxel world"), std::string::npos) << f.error();
}

TEST(ScriptVoxels, GoesWithTheScriptThatMadeIt) {
    Fixture f;
    ASSERT_TRUE(f.run(kWorld, "level.lua")) << f.error();
    EXPECT_EQ(f.voxels.worlds().size(), 1u);
    f.vm.unload("level.lua");
    EXPECT_EQ(f.voxels.worlds().size(), 0u);
}

TEST(ScriptVoxels, CopyAsLuaMakesTheSameWorld) {
    Fixture f;
    ASSERT_TRUE(f.run(kWorld)) << f.error();
    f.voxels.finish();
    const std::string lua = ScriptVoxels::toLua(*f.voxels.worlds()[0]);
    EXPECT_NE(lua.find("name = \"test hill\""), std::string::npos) << lua;
    ASSERT_TRUE(f.run("w2 = " + lua)) << f.error() << "\n" << lua;
    f.voxels.finish();
    ASSERT_EQ(f.voxels.worlds().size(), 2u);
    EXPECT_EQ(f.voxels.worlds()[0]->field->hash(), f.voxels.worlds()[1]->field->hash());
}

TEST(ScriptVoxels, FarGroundIsCoarserAndComesBack) {
    // 4 x 4 chunks of smooth ground at a 1 m cell, the camera at one corner: with far ground on, the
    // chunks over 40 m away are meshed from every 2nd or 4th point (khy/VoxelLod.h); off, all full again.
    Fixture f;
    ASSERT_TRUE(f.run(R"(
      w = voxel.create{ name = "far", pos = Vec(0, 0, 0), size = Vec(128, 32, 128), cell = 1.0, seed = 3,
        groundY = 12, hills = 4, caves = 0, overhang = 0, materials = { { name = "dirt", color = Vec(0.4, 0.3, 0.2) } } }
    )")) << f.error();
    f.voxels.finish();
    auto settle = [&] {
        for (int i = 0; i < 60; ++i) {
            f.voxels.update(0.3f);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        f.voxels.finish();
    };
    f.voxels.setCamera(glm::vec3(0.0f, 20.0f, 0.0f));
    settle();
    const size_t fullTris = f.voxels.worlds()[0]->stats.triangles;
    ASSERT_TRUE(f.run("d, l = voxel.farGround(40, 2)")) << f.error();
    settle();
    const ScriptVoxels::Stats far = f.voxels.worlds()[0]->stats;
    std::printf("[ voxels ] full %zu triangles; far ground on: %zu, %zu chunks coarser\n", fullTris, far.triangles, far.coarseChunks);
    EXPECT_DOUBLE_EQ(std::stod(f.str("d")), 40.0);
    EXPECT_GE(far.coarseChunks, 8u);
    EXPECT_LT(double(far.triangles), 0.6 * double(fullTris));
    ASSERT_TRUE(f.run("voxel.farGround(0)")) << f.error();
    settle();
    EXPECT_EQ(f.voxels.worlds()[0]->stats.coarseChunks, 0u);
    EXPECT_NEAR(double(f.voxels.worlds()[0]->stats.triangles), double(fullTris), 0.05 * double(fullTris));
}

// 163 P2: holes = true cuts the terrain where the world owns the ground once it is drawn, and puts it back when
// switched off, regenerated (then cut again) and removed. Only the samples it took come back.
TEST(ScriptVoxels, HolesCutTheTerrainOnceReadyAndPutItBack) {
    Fixture f;
    Terrain land(64.0f, 65); // flat, 1 m spacing, corner (-32, 0, -32)
    land.setHole(32, 32, true); // the game's own hole at (0, 0)
    f.voxels.setGround([&](float x, float z, float& h) {
        if (!land.contains(x, z)) return false;
        h = land.heightAt(x, z);
        return true;
    });
    int cuts = 0, fills = 0;
    ScriptVoxels::TerrainHoles holes;
    holes.cut = [&](const glm::vec2& lo, const glm::vec2& hi, float radius, std::vector<uint32_t>& taken) -> uint64_t {
        ++cuts;
        land.cutArea(lo, hi, radius, taken);
        return 7;
    };
    holes.fill = [&](uint64_t which, const std::vector<uint32_t>& samples) {
        ++fills;
        EXPECT_EQ(which, 7u);
        land.fillSamples(samples);
    };
    f.voxels.setTerrainHoles(holes);
    ASSERT_TRUE(f.run(R"(
      w = voxel.create{ name = "owned", pos = Vec(-8, -4, -8), size = Vec(16, 8, 16), cell = 0.5, seed = 2,
        ground = "terrain", holes = true, edge = 4, caves = 0, overhang = 0 }
    )")) << f.error();
    EXPECT_EQ(land.holeCount(), 1u) << "nothing is cut before the voxel ground is drawn";
    f.voxels.finish();
    // Half the 4 m edge fade inside the box: x and z from -6 to 6, 13 x 13 samples, one a hole already.
    EXPECT_EQ(cuts, 1);
    EXPECT_EQ(land.holeCount(), size_t(13 * 13));
    EXPECT_TRUE(land.holeSample(32 - 6, 32 + 6));
    EXPECT_FALSE(land.holeSample(32 - 7, 32));
    ASSERT_TRUE(f.run("n = voxel.holes(w, false)")) << f.error();
    EXPECT_EQ(land.holeCount(), 1u);
    ASSERT_TRUE(f.run("n = voxel.holes(w)")) << f.error();
    EXPECT_EQ(land.holeCount(), size_t(13 * 13));
    EXPECT_EQ(f.str("n"), "168");
    EXPECT_NE(ScriptVoxels::toLua(*f.voxels.worlds()[0]).find("holes = true"), std::string::npos);
    // Regenerated: the terrain back while it is made, cut again once it is drawn.
    ASSERT_TRUE(f.run("voxel.regenerate(w, { seed = 3 })")) << f.error();
    EXPECT_EQ(land.holeCount(), 1u);
    f.voxels.finish();
    EXPECT_EQ(land.holeCount(), size_t(13 * 13));
    ASSERT_TRUE(f.run("voxel.remove(w)")) << f.error();
    EXPECT_EQ(land.holeCount(), 1u);
    EXPECT_TRUE(land.holeSample(32, 32));
    EXPECT_EQ(cuts, fills);
    // Holes need the terrain as the ground.
    EXPECT_FALSE(f.run("voxel.create{ pos = Vec(0, 0, 0), size = Vec(8, 8, 8), holes = true }"));
    EXPECT_NE(f.error().find("holes = true"), std::string::npos);
}

// 163 P2: the shared material table. A material that names a terrain layer is drawn with the terrain's look; a
// chunk is drawn that way only when every vertex has a layer, and the layer travels in the uv's corner.
TEST(ScriptVoxels, MaterialsBorrowTheTerrainsLayers) {
    EXPECT_EQ(ScriptVoxels::layerUv(0), glm::vec2(0.0f, 0.0f));
    EXPECT_EQ(ScriptVoxels::layerUv(1), glm::vec2(1.0f, 0.0f));
    EXPECT_EQ(ScriptVoxels::layerUv(2), glm::vec2(0.0f, 1.0f));
    EXPECT_EQ(ScriptVoxels::layerUv(3), glm::vec2(1.0f, 1.0f));
    Fixture f;
    f.voxels.setGround([](float, float, float& h) {
        h = 4.0f;
        return true;
    });
    const char* names[] = { "grass", "rock", "dirt", "snow" };
    ScriptVoxels::TerrainLayers layers;
    layers.index = [&](const std::string& n) {
        for (int i = 0; i < 4; ++i)
            if (n == names[i]) return i;
        return -1;
    };
    f.voxels.setTerrainLayers(layers);
    const std::string make = R"(
      w = voxel.create{ name = "layered", pos = Vec(0, 0, 0), size = Vec(16, 8, 16), cell = 0.5, seed = 5,
        ground = "terrain", caves = 0, overhang = 0, edge = 0,
        materials = {
          { name = "grass", color = Vec(0.3, 0.5, 0.2), layer = "grass", steep = "dirt" },
          { name = "dirt", color = Vec(0.45, 0.33, 0.22), layer = DIRT },
          { name = "stone", color = Vec(0.5, 0.5, 0.5), layer = "rock" },
        } }
    )";
    ASSERT_TRUE(f.run("DIRT = 'dirt'" + make)) << f.error();
    f.voxels.finish();
    const ScriptVoxels::World& all = *f.voxels.worlds()[0];
    size_t drawn = 0;
    for (const auto& c : all.chunks) drawn += c.triangles ? 1 : 0;
    ASSERT_GT(drawn, 0u);
    EXPECT_EQ(all.stats.layeredChunks, drawn) << "every material has a layer: every chunk with triangles";
    EXPECT_NE(ScriptVoxels::toLua(all).find("layer = \"grass\""), std::string::npos);
    // A layer the terrain doesn't have: that material shows its colour, so the chunks holding it do too.
    ASSERT_TRUE(f.run("voxel.remove(w) DIRT = 'mud'" + make)) << f.error();
    f.voxels.finish();
    const ScriptVoxels::World& some = *f.voxels.worlds()[0];
    size_t withLayer = 0;
    for (const auto& c : some.chunks) withLayer += c.layered ? 1 : 0;
    EXPECT_EQ(some.stats.layeredChunks, withLayer);
    // A layer needs the terrain as the ground.
    EXPECT_FALSE(f.run("voxel.create{ pos = Vec(0, 0, 0), size = Vec(8, 8, 8), materials = { { name = 'a', layer = 'grass' } } }"));
    EXPECT_NE(f.error().find("ground = 'terrain'"), std::string::npos);
}
