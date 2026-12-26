// terrain.* from Lua with a physics world: collision bodies, saving, erosion,
// rivers, biomes, water and streaming (ScriptTerrain.cpp; docs/TERRAIN.md).
#include "TestEnv.h"
#include "khy/DevTools.h"
#include "khy/RigidWorld.h"
#include "khy/Text.h"
#include "khy/ScriptTerrain.h"
#include "khy/ScriptVM.h"
#include "khy/Terrain.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

namespace {

std::string lastError(const khy::ScriptVM& vm) { return vm.errors().empty() ? std::string() : vm.errors().back().message; }

khy::RigidWorld::Settings single() {
    khy::RigidWorld::Settings s;
    s.threads = 0;
    return s;
}

// Runs the test in a folder of its own: terrain.save writes terrain/<name>.kkterrain there.
struct InTempDir {
    std::filesystem::path before = std::filesystem::current_path();
    std::filesystem::path dir;
    explicit InTempDir(const char* name) : dir(khy_test::tempRoot() / name) {
        std::filesystem::remove_all(dir);
        std::filesystem::create_directories(dir);
        std::filesystem::current_path(dir);
    }
    ~InTempDir() {
        std::filesystem::current_path(before);
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

} // namespace

TEST(ScriptTerrain, CollisionFollowsEditsAfterTheDelay) {
    khy::RigidWorld world(single());
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, &world);
    st.bind(vm);
    ASSERT_TRUE(vm.runString("assert(terrain.create{ size = 64, resolution = 65, flat = true, rock = false, rockSlope = 2 })", "w.lua")) << lastError(vm);
    // The body is there at once (the next line may place things on it), one heightfield.
    const uint32_t first = st.collisionBody();
    ASSERT_NE(first, khy::RigidWorld::kNoBody);
    EXPECT_EQ(world.bodyCount(), 1u);
    EXPECT_FALSE(st.terrain()->autoRock);
    EXPECT_FLOAT_EQ(st.terrain()->rockSlope, 5.0f); // clamped to 5..89
    // A brush stroke waits for the strokes to stop (collisionDelay) before the body is rebuilt.
    ASSERT_TRUE(vm.runString("terrain.raise(Vec(0, 0, 0), 8, 3)", "w.lua")) << lastError(vm);
    st.update(st.collisionDelay * 0.5f, glm::vec3(0.0f));
    EXPECT_EQ(st.collisionBody(), first);
    st.update(st.collisionDelay, glm::vec3(0.0f));
    EXPECT_NE(st.collisionBody(), first);
    EXPECT_EQ(world.bodyCount(), 1u); // the old one went
    // A hole rebuilds at once (whatever stands there falls in now).
    const uint32_t second = st.collisionBody();
    ASSERT_TRUE(vm.runString("local n = terrain.hole(Vec(20, 0, 20), 3); assert(n > 0 and terrain.info().holes == n and terrain.isHole(20, 20))", "w.lua")) << lastError(vm);
    EXPECT_NE(st.collisionBody(), second);
    // terrain.remove takes the body away with the land.
    ASSERT_TRUE(vm.runString("terrain.remove(); assert(not terrain.exists())", "w.lua")) << lastError(vm);
    EXPECT_EQ(world.bodyCount(), 0u);
}

TEST(ScriptTerrain, SavedTerrainComesBackAndBadNamesAreRefused) {
    InTempDir tmp("khy_script_terrain_save");
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, nullptr);
    st.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        local none, why = terrain.save("early")
        assert(none == nil and why:find("no terrain"), why)
        assert(terrain.create{ size = 32, resolution = 33, seed = 3, height = 10,
                               layers = { { color = Vec(0.1, 0.9, 0.1) }, nil, { color = Vec(0.4, 0.4, 0.4) } } })
        terrain.raise(Vec(0, 0, 0), 4, 5)
        h = terrain.height(0, 0)
        local path = assert(terrain.save("island_1"))
        assert(path == "terrain/island_1.kkterrain", path)
        terrain.remove()
        assert(terrain.create{ saved = "island_1" })
        assert(math.abs(terrain.height(0, 0) - h) < 1e-4)
        local missing, why2 = terrain.create{ saved = "nope" }
        assert(missing == nil and why2:find("nope"), why2)
    )", "w.lua")) << lastError(vm);
    EXPECT_TRUE(std::filesystem::is_regular_file(tmp.dir / "terrain" / "island_1.kkterrain"));
    EXPECT_FLOAT_EQ(st.terrain()->layers[0].color.g, 0.9f);
    for (const char* bad : { "terrain.save('../up')", "terrain.save('a.b')", "terrain.save('')", "terrain.create{ saved = 'x/y' }" }) {
        EXPECT_FALSE(vm.runString(bad, "w.lua")) << bad;
        EXPECT_NE(lastError(vm).find("plain name"), std::string::npos) << bad << ": " << lastError(vm);
    }
}

// Kees 2026-12-19 (KD street): land cut in the editor must stay cut. terrain.info().edited says the editor's saved brush
// work (terrain_editor.kkterrain) went on this land, so a script that paints, sinks or cuts the land every run skips it.
TEST(ScriptTerrain, InfoSaysWhenTheEditorsSavedWorkIsOnTheLand) {
    InTempDir tmp("khy_script_terrain_edited");
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, nullptr);
    st.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        assert(terrain.create{ size = 32, resolution = 33, flat = true })
        assert(terrain.info().edited == false, "no saved editor work yet")
        terrain.hole(Vec(4, 0, 4), 2)
    )", "w.lua")) << lastError(vm);
    std::string where, error;
    ASSERT_TRUE(st.saveEdits(&where, &error)) << error;
    EXPECT_TRUE(std::filesystem::is_regular_file(tmp.dir / "terrain_editor.kkterrain")) << where;
    ASSERT_TRUE(vm.runString(R"(
        terrain.remove()
        assert(terrain.create{ size = 32, resolution = 33, flat = true })
        local info = terrain.info()
        assert(info.edited == true, "the saved work went on the same land")
        assert(info.holes > 0 and terrain.isHole(4, 4), "and the cut is back")
        terrain.remove()
        -- G960: a script that asks for its own land only (a game's "before" run) gets no cut and no edited flag
        assert(terrain.create{ size = 32, resolution = 33, flat = true, edits = false })
        assert(terrain.info().edited == false and not terrain.isHole(4, 4), "edits = false: the land as the script makes it")
        terrain.remove()
        assert(terrain.create{ size = 64, resolution = 65, flat = true })
        assert(terrain.info().edited == false, "other land: the saved work is not put on it")
    )", "w.lua")) << lastError(vm);
}

// R46: changing a land setting in the editor ran the land's script again, which put back only the saved file: strokes not
// saved yet were gone, and once saved, another seed showed nothing, since the file holds every height.
TEST(ScriptTerrain, BrushStrokesStayOnOtherHillsSavedOrNot) {
    InTempDir tmp("khy_script_terrain_strokes");
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, nullptr);
    st.bind(vm);
    std::map<std::string, std::vector<float>> changed;
    st.settingsOverride = &changed;
    // The script levels a yard itself every time, unless the editor's saved work is on the land (as Kreative Destruction's does).
    const char* make = R"(
        if terrain.exists() then terrain.remove() end
        assert(terrain.create{ size = 64, resolution = 65, height = 12, seed = 7, pos = Vec(0, 0, 0) })
        if not terrain.info().edited then terrain.flatten(Vec(-12, 0, -12), 6, 30) end
    )";
    const auto run = [&](const char* code) { return [&vm, code] { return vm.runString(code, "land.lua"); }; };
    ASSERT_TRUE(run(make)()) << lastError(vm);
    const auto height = [&](int x, int z) {
        khy::Terrain::Rect r;
        r.x0 = r.x1 = x;
        r.z0 = r.z1 = z;
        return st.terrain()->copyPatch(r).heights.at(0);
    };
    const auto stroke = [&](float x, float z, float metres) {
        const glm::vec3 c = st.terrain()->corner();
        st.beginStrokes();
        st.edited(st.terrain()->raise(glm::vec3(c.x + x, 0.0f, c.z + z), 4.0f, metres));
    };
    const float bare7 = height(48, 48), yard7 = height(20, 20);
    stroke(48.0f, 48.0f, 5.0f);
    EXPECT_NEAR(height(48, 48), bare7 + 5.0f, 0.01f);

    // Not saved: another seed, and the script runs again.
    changed["seed"] = { 8.0f };
    ASSERT_TRUE(st.remake(run(make))) << lastError(vm);
    const float raised8 = height(48, 48), far8 = height(5, 60);
    {
        khy::ScriptVM vm2;
        khy::ScriptTerrain bare(nullptr, nullptr);
        bare.bind(vm2);
        bare.settingsOverride = &changed;
        ASSERT_TRUE(vm2.runString(make, "land.lua")) << lastError(vm2);
        khy::Terrain::Rect all;
        all.x1 = all.z1 = 64;
        const khy::Terrain::Patch p = bare.terrain()->copyPatch(all);
        EXPECT_NEAR(raised8, p.heights[48 * 65 + 48] + 5.0f, 0.01f) << "the stroke is gone, or the old hills came along";
        EXPECT_FLOAT_EQ(far8, p.heights[60 * 65 + 5]) << "away from the stroke: the new hills";
        EXPECT_FLOAT_EQ(height(20, 20), p.heights[20 * 65 + 20]) << "the script's own yard, once";
    }

    // Saved in this session: another seed still gives other hills.
    ASSERT_TRUE(st.saveEdits());
    changed["seed"] = { 7.0f };
    ASSERT_TRUE(st.remake(run(make))) << lastError(vm);
    EXPECT_NEAR(height(48, 48), bare7 + 5.0f, 0.01f);
    EXPECT_NEAR(height(20, 20), yard7, 0.01f);

    // The rest needs the land as it was before the saved work went on it, which a shipped game doesn't keep: it has no editor.
    if (!khy::dev::kEnabled) GTEST_SKIP() << "no editor in a shipping build";

    // The next session: the saved work goes on at terrain.create, a new stroke comes on top, and the seed changes again.
    ASSERT_TRUE(st.saveEdits());
    khy::ScriptVM vm3;
    khy::ScriptTerrain next(nullptr, nullptr);
    next.bind(vm3);
    next.settingsOverride = &changed;
    const auto again = [&] { return vm3.runString(make, "land.lua"); };
    ASSERT_TRUE(again()) << lastError(vm3);
    ASSERT_TRUE(vm3.runString("assert(terrain.info().edited)", "land.lua")) << lastError(vm3);
    const khy::Terrain::Rect dug = [&] {
        next.beginStrokes();
        return next.terrain()->raise(next.terrain()->corner() + glm::vec3(10.0f, 0.0f, 48.0f), 4.0f, -3.0f);
    }();
    next.edited(dug);
    changed["seed"] = { 8.0f };
    // A typo in the file first: no land, but the strokes wait for the run that works.
    EXPECT_FALSE(next.remake([&] { return vm3.runString("terrain.remove() this is no Lua", "land.lua") || (next.clear(), false); }));
    EXPECT_EQ(next.strokesOwner(), "land.lua");
    ASSERT_TRUE(next.remake(again)) << lastError(vm3);
    khy::Terrain::Rect all;
    all.x1 = all.z1 = 64;
    const khy::Terrain::Patch p = next.terrain()->copyPatch(all);
    EXPECT_NEAR(p.heights[48 * 65 + 48], raised8, 0.01f) << "the saved stroke on the new hills";
    EXPECT_FLOAT_EQ(p.heights[60 * 65 + 5], far8) << "the new hills, not the saved file's";
    changed["seed"] = { 7.0f };
    ASSERT_TRUE(next.remake(again)) << lastError(vm3);
    khy::Terrain::Rect at;
    at.x0 = at.x1 = 10;
    at.z0 = at.z1 = 48;
    const float dugNow = next.terrain()->copyPatch(at).heights.at(0);
    ASSERT_TRUE(st.terrain());
    EXPECT_NEAR(dugNow, height(10, 48) - 3.0f, 0.02f) << "the stroke not saved yet, after two changes of seed";
}

// The Terrain row (Kees 19 Dec: "adjust some parameters, the position, the size, the mountains"): what terrain.create was
// given is kept by setting, the editor's change wins the next time the land is made, and from = "data/...#/..." is kept.
TEST(ScriptTerrain, TheEditorsSettingsWinTheNextTimeTheLandIsMade) {
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, nullptr);
    st.bind(vm);
    std::map<std::string, std::vector<float>> changed;
    st.settingsOverride = &changed;
    const char* make = R"(
        if terrain.exists() then terrain.remove() end
        assert(terrain.create{ size = 64, resolution = 65, height = 12, seed = 7, pos = Vec(-32, 0, -32), flat = true,
                               from = "data/land.json#/town1" })
    )";
    ASSERT_TRUE(vm.runString(make, "look.lua")) << lastError(vm);
    ASSERT_EQ(st.madeWith().count("size"), 1u);
    EXPECT_FLOAT_EQ(st.madeWith().at("size")[0], 64.0f);
    EXPECT_EQ(st.madeWith().at("pos"), (std::vector<float>{ -32.0f, 0.0f, -32.0f }));
    EXPECT_FLOAT_EQ(st.madeWith().at("flat")[0], 1.0f);
    EXPECT_EQ(st.madeWith().count("seed"), 1u) << "a flat land keeps its hills' settings too, so the editor can turn them on";
    EXPECT_EQ(st.from(), "data/land.json#/town1");
    ASSERT_TRUE(vm.runString("assert(terrain.info().from == 'data/land.json#/town1')", "look.lua")) << lastError(vm);
    changed["size"] = { 32.0f };
    changed["pos"] = { 0.0f, 0.0f, 0.0f };
    changed["height"] = { 1.0f, 2.0f }; // the wrong count: not used
    ASSERT_TRUE(vm.runString(make, "look.lua")) << lastError(vm);
    EXPECT_FLOAT_EQ(st.terrain()->size(), 32.0f);
    EXPECT_FLOAT_EQ(st.madeWith().at("size")[0], 32.0f);
    EXPECT_FLOAT_EQ(st.given().at("size")[0], 64.0f) << "the script's own number stays known: the reset arrow's";
    EXPECT_FLOAT_EQ(st.madeWith().at("height")[0], 12.0f);
    EXPECT_FLOAT_EQ(st.terrain()->corner().x, -16.0f); // pos is the land's middle
    EXPECT_EQ(st.owner(), "look.lua");
}

// Every setting the Inspector shows is one of terrain.create's, once, with a sane range.
TEST(ScriptTerrain, TheSettingsTableNamesEachFieldOnce) {
    std::set<std::string> keys;
    for (const khy::ScriptTerrain::Setting& s : khy::ScriptTerrain::settings()) {
        EXPECT_TRUE(keys.insert(s.key).second) << s.key;
        EXPECT_TRUE(s.count == 1 || s.count == 3) << s.key;
        EXPECT_LE(s.min, s.max) << s.key;
        EXPECT_FALSE(std::string(s.label).empty()) << s.key;
        EXPECT_FALSE(std::string(s.tip).empty()) << s.key;
    }
    for (const char* k : { "pos", "size", "height", "seed", "flat", "plain", "rim" }) EXPECT_EQ(keys.count(k), 1u) << k;
}

TEST(ScriptTerrain, ErosionRiversAndBiomesFromLua) {
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, nullptr);
    st.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        assert(terrain.create{ size = 128, resolution = 129, seed = 9, height = 30, ridged = true, octaves = 4, roughness = 0.45, feature = 60 })
        local before = terrain.height(10, 10)
        terrain.erode{ droplets = 4000, seed = 2, lifetime = 30, radius = 2, capacity = 4 }
        terrain.erode() -- the defaults
        changed = terrain.height(10, 10) ~= before
        -- A river from the highest corner runs down; layer = false leaves the paint alone.
        local best, top = nil, -1e9
        for x = -60, 60, 10 do for z = -60, 60, 10 do
            local y = terrain.height(x, z)
            if y > top then best, top = Vec(x, y, z), y end
        end end
        local path = terrain.river{ source = best, width = 3, depth = 1, layer = "dirt", length = 400 }
        assert(#path >= 2, #path)
        assert(path[#path].y <= path[1].y + 1e-3)
        local dry = terrain.river{ source = best, layer = false }
        assert(#dry >= 1)
        terrain.biomes{ seed = 4, scale = 0.01, blend = 2,
            { layer = "snow", height = { 15, 1000 } },
            { layer = 4, slope = { 35, 90 } },
            { layer = "dirt", moisture = { 0.6, 1 } } }
    )", "w.lua")) << lastError(vm);
    EXPECT_FALSE(vm.runString("terrain.biomes{ seed = 1 }", "w.lua"));
    EXPECT_NE(lastError(vm).find("at least one rule"), std::string::npos) << lastError(vm);
    EXPECT_FALSE(vm.runString("terrain.biomes{ { layer = 'lava' } }", "w.lua"));
    EXPECT_FALSE(vm.runString("terrain.erode()", "other.lua")); // not its terrain
    EXPECT_NE(lastError(vm).find("belongs to w.lua"), std::string::npos) << lastError(vm);
}

TEST(ScriptTerrain, WaterWetsTheGroundUnderIt) {
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, nullptr);
    st.bind(vm);
    EXPECT_EQ(st.waterAdded({ -5.0f, -5.0f }, { 5.0f, 5.0f }, 1.0f, [](const glm::vec2&, float&) { return false; }), 0u); // no terrain
    ASSERT_TRUE(vm.runString("assert(terrain.create{ size = 64, resolution = 65, flat = true })", "w.lua")) << lastError(vm);
    // A pond at 0.5 m over flat ground at 0: everything inside is under water.
    EXPECT_EQ(st.waterAdded({ -5.0f, -5.0f }, { 5.0f, 5.0f }, 1.0f,
                            [](const glm::vec2& p, float& level) {
                                level = 0.5f;
                                return glm::length(p) < 4.0f;
                            }),
              0u); // nothing was scattered to take away
    EXPECT_GT(st.terrain()->wetAt(0.0f, 0.0f), 0.5f);
    EXPECT_EQ(st.terrain()->wetAt(25.0f, 25.0f), 0.0f);
}

TEST(ScriptTerrain, StreamedTilesLoadAroundTheCameraFromLua) {
    khy::RigidWorld world(single());
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, &world);
    st.bind(vm);
    // What a stream refuses, as false and why.
    ASSERT_TRUE(vm.runString(R"(
        assert(terrain.streamInfo() == nil)
        local function refused(t, words)
            local ok, why = terrain.stream(t)
            assert(ok == false and why:find(words, 1, true), tostring(why))
        end
        refused({ tile = 4 }, "8 to 8192")
        refused({ tile = 64, resolution = 3 }, "resolution is")
        refused({ tile = 64, resolution = 33, loadRadius = 0 }, "loadRadius")
        refused({ tile = 64, resolution = 33, x = { -300, 300 }, z = { -300, 300 } }, "too many tiles")
        refused({ tile = 64, resolution = 33, files = "../elsewhere" }, "relative path")
    )", "w.lua")) << lastError(vm);
    ASSERT_TRUE(vm.runString(R"(
        assert(terrain.stream{ tile = 64, resolution = 33, base = 2, seed = 5, height = 12, feature = 120,
                               octaves = 3, roughness = 0.5, ridged = false, x = { 2, -2 }, z = { -2, 2 },
                               loadRadius = 70, unloadRadius = 90, requiredRadius = 20 })
        -- Nothing is in yet: heights are nil, ground is unchanged.
        local y, on = terrain.height(1, 1)
        assert(y == nil and on == false)
        assert(terrain.normal(1, 1) == nil)
        assert(terrain.ground(Vec(1, 7, 1)).y == 7)
    )", "w.lua")) << lastError(vm);
    // Another script can't take it over, nor make a terrain beside it.
    ASSERT_TRUE(vm.runString("local ok, why = terrain.stream{ tile = 64 }; assert(not ok and why:find('belongs to w.lua'))", "b.lua")) << lastError(vm);
    EXPECT_FALSE(vm.runString("terrain.create{ flat = true }", "w.lua"));
    EXPECT_NE(lastError(vm).find("streamed"), std::string::npos) << lastError(vm);
    // Tiles load on worker threads; give them a few seconds at most.
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
    while (std::chrono::steady_clock::now() < until) {
        st.update(1.0f / 60.0f, glm::vec3(1.0f, 0.0f, 1.0f));
        if (st.stream()->ready() && st.streamedTiles() >= 4) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    ASSERT_GE(st.streamedTiles(), 4u);
    EXPECT_EQ(world.bodyCount(), st.streamedTiles()); // a heightfield per tile
    ASSERT_TRUE(vm.runString(R"(
        local info = terrain.streamInfo()
        assert(info.ready and info.loaded >= 4 and info.progress == 1, info.loaded)
        assert(#info.tiles == info.loaded)
        local y, on = terrain.height(Vec(1, 0, 1))
        assert(on and y > -50 and y < 50, tostring(y))
        assert(terrain.normal(1, 1).y > 0)
        assert(math.abs(terrain.ground(Vec(1, 99, 1)).y - y) < 1e-4)
    )", "w.lua")) << lastError(vm);
    // Moving far away lets the near tiles go, and their bodies with them.
    for (int i = 0; i < 600 && st.streamedTiles() > 0 && st.stream()->tilesLoaded() > 0; ++i) {
        st.update(1.0f / 60.0f, glm::vec3(1000.0f, 0.0f, 1000.0f));
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    EXPECT_EQ(world.bodyCount(), st.streamedTiles());
    // Only the owner stops it.
    ASSERT_TRUE(vm.runString("terrain.streamStop()", "b.lua"));
    EXPECT_NE(st.stream(), nullptr);
    ASSERT_TRUE(vm.runString("terrain.streamStop(); assert(terrain.streamInfo() == nil)", "w.lua")) << lastError(vm);
    EXPECT_EQ(world.bodyCount(), 0u);
    ASSERT_TRUE(vm.runString("assert(terrain.create{ flat = true, size = 16, resolution = 17 })", "w.lua")) << lastError(vm);
    ASSERT_TRUE(vm.runString("local ok, why = terrain.stream{ tile = 64 }; assert(not ok and why:find('one or the other'))", "w.lua")) << lastError(vm);
}

// Grazing (ScriptTerrain::graze, docs/WILDLIFE.md): a bite shortens the
// grass round an animal, only grass, never below the stub, and it grows back.
TEST(ScriptTerrain, GrazedGrassGrowsBack) {
    khy::RigidWorld world(single());
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, &world);
    st.bind(vm);
    ASSERT_TRUE(vm.runString("assert(terrain.create{ size = 64, resolution = 65, flat = true, rock = false })", "w.lua")) << lastError(vm);
    // terrain.grass's tufts need the GPU's models; the same group without them.
    khy::Terrain::ScatterRule rule;
    rule.density = 150.0f; // 1.5 a square metre, under the cap
    rule.maxCount = 20000;
    rule.seed = 3;
    const std::vector<khy::Terrain::Placement> tufts = st.terrain()->scatter(rule);
    ASSERT_GT(tufts.size(), 100u);
    st.addGrass(tufts);
    const glm::vec3 mid = st.terrain()->corner() + glm::vec3(32.0f, 0.0f, 32.0f);
    const float x = mid.x, z = mid.z;
    const float before = st.grassAt(x, z, 3.0f);
    ASSERT_GT(before, 5.0f);
    EXPECT_EQ(st.grazedCount(), 0u);
    // Two bites of 0.5: the tufts are down to their stubs, the grass round them untouched.
    const float eaten = st.graze(x, z, 3.0f, 0.5f) + st.graze(x, z, 3.0f, 0.5f);
    EXPECT_NEAR(eaten, 0.85f * before, 0.01f * before); // all but the stub of each
    EXPECT_NEAR(st.grassAt(x, z, 3.0f), 0.0f, 1e-4f);
    EXPECT_GT(st.grassAt(x + 10.0f, z + 10.0f, 3.0f), 5.0f);
    EXPECT_EQ(st.graze(x, z, 3.0f, 0.5f), 0.0f); // nothing left to eat
    const size_t bitten = st.grazedCount();
    EXPECT_GT(bitten, 5u);
    // From Lua too.
    ASSERT_TRUE(vm.runString("assert(terrain.graze(" + khy::floatText(double(x - 10.0f)) + ", " + khy::floatText(double(z - 10.0f)) + ", 2, 0.3) > 0)", "w.lua")) << lastError(vm);
    // Half the regrowth time: half back; all of it: whole again and forgotten.
    st.grassRegrowth = 0.1f;
    st.update(4.25f, glm::vec3(0.0f));
    EXPECT_NEAR(st.grassAt(x, z, 3.0f), before * 0.5f, 0.05f * before);
    st.update(10.0f, glm::vec3(0.0f));
    EXPECT_NEAR(st.grassAt(x, z, 3.0f), before, 1e-3f * before);
    EXPECT_EQ(st.grazedCount(), 0u);
}

// G919: while the game is paused the scripts' update does not run, so the editor's sculpting stayed undrawn and the body
// unchanged until a reopen. updateAfterEdit (called by the paused editor each frame) catches the land up, for 300 frames after
// the last edit, and lets no time pass for the grass.
TEST(ScriptTerrain, ThePausedEditorsSculptingIsCaughtUpWithoutTheGameRunning) {
    khy::RigidWorld world(single());
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, &world);
    st.bind(vm);
    ASSERT_TRUE(vm.runString("assert(terrain.create{ size = 64, resolution = 65, flat = true, rock = false })", "w.lua")) << lastError(vm);
    // Nothing edited: nothing to do.
    EXPECT_FALSE(st.updateAfterEdit(glm::vec3(0.0f)));
    khy::Terrain::ScatterRule rule;
    rule.density = 150.0f;
    rule.maxCount = 20000;
    rule.seed = 3;
    st.addGrass(st.terrain()->scatter(rule));
    const glm::vec3 mid = st.terrain()->corner() + glm::vec3(32.0f, 0.0f, 32.0f);
    st.graze(mid.x, mid.z, 3.0f, 0.5f);
    const float bitten = st.grassAt(mid.x, mid.z, 3.0f);
    st.grassRegrowth = 0.1f; // a second's update would bring back a tenth
    // A stroke, then a second of paused frames: the body is rebuilt after the delay, the grass is as it was.
    const uint32_t first = st.collisionBody();
    ASSERT_TRUE(vm.runString("terrain.raise(Vec(0, 0, 0), 8, 3)", "w.lua")) << lastError(vm);
    for (int i = 0; i < 60; ++i) EXPECT_TRUE(st.updateAfterEdit(glm::vec3(0.0f))); // with no GPU its chunks stay to be built
    EXPECT_NE(st.collisionBody(), first);
    EXPECT_EQ(world.bodyCount(), 1u);
    EXPECT_NEAR(st.grassAt(mid.x, mid.z, 3.0f), bitten, 1e-4f + 1e-4f * bitten);
    // It stops 300 frames after the last edit.
    for (int i = 60; i < 300; ++i) st.updateAfterEdit(glm::vec3(0.0f));
    EXPECT_FALSE(st.updateAfterEdit(glm::vec3(0.0f)));
}

// G401: biomes' land is 240 m across but the camera draws 100 m by default, so ground and trees past that were cut off (rocks
// floated over a ridge, oaks lost their trunks). The game must set a draw range that covers its land from the far side.
TEST(BiomesGame, DrawsFarEnoughToShowItsWholeLand) {
    std::ifstream in(std::filesystem::path(KHY_SOURCE_DIR) / "games/biomes/scripts/biomes.lua");
    ASSERT_TRUE(in.good());
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::smatch size, range;
    ASSERT_TRUE(std::regex_search(text, size, std::regex(R"(local SIZE, RES = (\d+),)")));
    ASSERT_TRUE(std::regex_search(text, range, std::regex(R"(local DRAW_RANGE = (\d+))")));
    EXPECT_NE(text.find("camera.range(DRAW_RANGE)"), std::string::npos);
    // The diagonal of the land is the longest sight line across it.
    EXPECT_GE(std::stof(range[1]), std::stof(size[1]) * 1.41f);
}

// Packaging (G465): water.river failed on the phone with "failed to open shader file: shaders/ocean.vert.spv" because only
// sea_demo, surf_demo, crowd_demo and the showcase built the ocean shaders. A shader that engine API code opens must be in an
// engine_add_shader list of engine/CMakeLists.txt, or an APK of a game that does not list it lacks it.
TEST(Packaging, TheShadersOfTheWaterApiShipWithTheEngine) {
    const std::filesystem::path root(KHY_SOURCE_DIR);
    auto slurp = [](const std::filesystem::path& p) {
        std::ifstream in(p);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    const std::string cmake = slurp(root / "engine/CMakeLists.txt");
    ASSERT_FALSE(cmake.empty());
    std::set<std::string> listed;
    const std::regex block(R"(foreach\(shader ([^)]*)\)\s*engine_add_shader)");
    for (std::sregex_iterator it(cmake.begin(), cmake.end(), block), end; it != end; ++it) {
        std::istringstream words((*it)[1].str());
        for (std::string w; words >> w;) listed.insert(w);
    }
    ASSERT_GT(listed.size(), 50u) << "the engine shader list was not read";
    const std::string source = slurp(root / "engine/src/OceanRenderer.cpp");
    ASSERT_FALSE(source.empty());
    int found = 0;
    const std::regex use(R"re("shaders/([a-z0-9_]+\.(?:vert|frag|comp))\.spv")re");
    for (std::sregex_iterator it(source.begin(), source.end(), use), end; it != end; ++it) {
        ++found;
        EXPECT_TRUE(listed.count((*it)[1].str())) << (*it)[1].str() << " is opened by OceanRenderer.cpp but is not in engine/CMakeLists.txt's engine_add_shader list";
    }
    EXPECT_GE(found, 2); // ocean.vert and ocean.frag
}

// G464: a game's baked impostor cards must ship with it (ModelModule::addImpostorFolder looks in games/<game>/impostors/ at run time); the
// Android build copies what the build folder holds, so khy_add_game puts them there. They are made from the project's art on each machine
// and stay out of git.
TEST(Packaging, ABakedGamesImpostorCardsAreCopiedNextToItsScripts) {
    const std::filesystem::path root(KHY_SOURCE_DIR);
    auto slurp = [](const std::filesystem::path& p) {
        std::ifstream in(p);
        return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    const std::string cmake = slurp(root / "CMakeLists.txt");
    ASSERT_FALSE(cmake.empty());
    const size_t at = cmake.find("function(khy_add_game");
    ASSERT_NE(at, std::string::npos);
    const size_t end = cmake.find("endfunction()", at);
    ASSERT_NE(end, std::string::npos);
    const std::string body = cmake.substr(at, end - at);
    EXPECT_NE(body.find("GLOB_RECURSE _khy_cards CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/impostors/*"), std::string::npos);
    EXPECT_NE(body.find("games/${TARGET}/impostors/${_card_rel}"), std::string::npos);
    EXPECT_NE(slurp(root / ".gitignore").find("/games/*/impostors/"), std::string::npos) << "baked cards are made from paid art: never committed";
    // The folder the engine reads at run time.
    EXPECT_NE(slurp(root / "engine/src/modules/ScriptModule.cpp").find("/ \"impostors\""), std::string::npos);
}

// G917: the editor's eye on the Terrain row hides the land's chunks for the run; the body stays (things stand on it), and
// the editor's pick ray (only the land's body accepted) meets it where the ground is.
TEST(ScriptTerrain, AHiddenLandStillHoldsThingsUpAndThePickRayMeetsIt) {
    khy::RigidWorld world(single());
    khy::ScriptVM vm;
    khy::ScriptTerrain st(nullptr, &world);
    st.bind(vm);
    ASSERT_TRUE(vm.runString("assert(terrain.create{ size = 64, resolution = 65, flat = true })", "w.lua")) << lastError(vm);
    const uint32_t ground = st.collisionBody();
    ASSERT_NE(ground, khy::RigidWorld::kNoBody);
    EXPECT_FALSE(st.hidden());
    st.setHidden(true);
    EXPECT_TRUE(st.hidden());
    EXPECT_EQ(st.collisionBody(), ground);
    EXPECT_EQ(world.bodyCount(), 1u);
    EXPECT_FALSE(st.drawsWith(nullptr));
    EXPECT_FALSE(st.drawsWith(&world)); // not one of its chunks
    const khy::RigidWorld::RayHit h = world.raycast(glm::vec3(5.0f, 50.0f, 5.0f), glm::vec3(0.0f, -1.0f, 0.0f), 200.0f,
                                                    [ground](khy::RigidWorld::BodyId b, khy::RigidWorld::Motion) { return b == ground; });
    ASSERT_TRUE(h.hit);
    EXPECT_EQ(h.body, ground);
    EXPECT_NEAR(h.point.y, st.terrain()->heightAt(5.0f, 5.0f), 0.05f);
    st.setHidden(false);
    EXPECT_FALSE(st.hidden());
}
