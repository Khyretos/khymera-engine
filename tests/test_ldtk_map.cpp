// ENG-F19: LDtk levels (khy/LdtkMap.h) and twod.ldtk.

#include "TestEnv.h"
#include "khy/LdtkMap.h"
#include "khy/ScriptTwoD.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include "TestOptional.h"

namespace {

// A 4 x 3 level of 16-pixel cells: a floor with a ramp, a platform, decor,
// a player; and a second level saved in its own file.
const char* kProject = R"({
 "jsonVersion": "1.5.3", "defaultGridSize": 16, "externalLevels": true,
 "defs": {
  "tilesets": [ { "uid": 10, "identifier": "Cave", "relPath": "art/cave.png", "pxWid": 64, "pxHei": 64, "tileGridSize": 16,
                  "spacing": 0, "padding": 0, "__cWid": 4, "__cHei": 4,
                  "enumTags": [ { "enumValueId": "Shiny", "tileIds": [ 5, 6 ] } ], "customData": [ { "tileId": 5, "data": "gem" } ] } ],
  "layers": [ { "uid": 1, "identifier": "Collisions", "type": "IntGrid",
                "intGridValues": [ { "value": 1, "identifier": "wall" }, { "value": 2, "identifier": "platform" },
                                   { "value": 3, "identifier": "ramp_up" }, { "value": 4, "identifier": "water" } ] } ]
 },
 "levels": [
  { "identifier": "Level_0", "iid": "l0", "worldX": 0, "worldY": 0, "pxWid": 64, "pxHei": 48, "__bgColor": "#203040",
    "fieldInstances": [ { "__identifier": "music", "__type": "String", "__value": "cave.ogg" } ],
    "layerInstances": [
     { "__identifier": "Things", "__type": "Entities", "__cWid": 4, "__cHei": 3, "__gridSize": 16, "__opacity": 1,
       "__pxTotalOffsetX": 0, "__pxTotalOffsetY": 0, "__tilesetDefUid": null, "visible": true, "layerDefUid": 3,
       "intGridCsv": [], "autoLayerTiles": [], "gridTiles": [],
       "entityInstances": [ { "__identifier": "Player", "iid": "p-1", "__grid": [0, 2], "__pivot": [0.5, 1], "__tags": ["hero"],
         "__tile": { "tilesetUid": 10, "x": 16, "y": 16, "w": 16, "h": 16 }, "width": 16, "height": 16, "px": [8, 32],
         "fieldInstances": [ { "__identifier": "hp", "__type": "Int", "__value": 3 },
                             { "__identifier": "boss", "__type": "Bool", "__value": true },
                             { "__identifier": "target", "__type": "Point", "__value": { "cx": 3, "cy": 0 } },
                             { "__identifier": "friends", "__type": "Array<String>", "__value": [ "a", "b" ] },
                             { "__identifier": "door", "__type": "EntityRef", "__value": { "entityIid": "door-1", "layerIid": "x", "levelIid": "l0", "worldIid": "w" } },
                             { "__identifier": "key", "__type": "String", "__value": null } ] } ] },
     { "__identifier": "Decor", "__type": "Tiles", "__cWid": 4, "__cHei": 3, "__gridSize": 16, "__opacity": 0.5,
       "__pxTotalOffsetX": 0, "__pxTotalOffsetY": 0, "__tilesetDefUid": 10, "visible": true, "layerDefUid": 2,
       "intGridCsv": [], "autoLayerTiles": [], "entityInstances": [],
       "gridTiles": [ { "px": [16, 0], "src": [16, 16], "f": 2, "t": 5, "a": 1 } ] },
     { "__identifier": "Collisions", "__type": "IntGrid", "__cWid": 4, "__cHei": 3, "__gridSize": 16, "__opacity": 1,
       "__pxTotalOffsetX": 0, "__pxTotalOffsetY": 0, "__tilesetDefUid": 10, "visible": true, "layerDefUid": 1,
       "intGridCsv": [ 0, 0, 0, 4,
                       0, 2, 2, 0,
                       1, 1, 1, 3 ],
       "autoLayerTiles": [ { "px": [0, 32], "src": [0, 0], "f": 0, "t": 0 }, { "px": [0, 32], "src": [16, 0], "f": 1, "t": 1 },
                           { "px": [16, 32], "src": [0, 0], "f": 0, "t": 0 } ],
       "gridTiles": [], "entityInstances": [] }
    ] },
  { "identifier": "Level_1", "iid": "l1", "worldX": 64, "worldY": 0, "pxWid": 32, "pxHei": 32, "__bgColor": "#000000",
    "externalRelPath": "project/Level_1.ldtkl", "layerInstances": null, "fieldInstances": [] }
 ]
})";

const char* kLevel1 = R"({ "identifier": "Level_1", "iid": "l1", "worldX": 64, "worldY": 0, "pxWid": 32, "pxHei": 32, "__bgColor": "#000000",
  "fieldInstances": [ { "__identifier": "dark", "__type": "Bool", "__value": true } ],
  "layerInstances": [ { "__identifier": "Collisions", "__type": "IntGrid", "__cWid": 2, "__cHei": 2, "__gridSize": 16, "__opacity": 1,
       "__pxTotalOffsetX": 0, "__pxTotalOffsetY": 0, "__tilesetDefUid": null, "visible": true, "layerDefUid": 1,
       "intGridCsv": [ 0, 0, 1, 1 ], "autoLayerTiles": [], "gridTiles": [], "entityInstances": [] } ] })";

khy::TiledReader memoryReader(std::map<std::string, std::string> byPath) {
    return [files = std::move(byPath)](const std::filesystem::path& p) -> std::optional<std::string> {
        const auto it = files.find(p.lexically_normal().generic_string());
        if (it == files.end()) return std::nullopt;
        return it->second;
    };
}

} // namespace

TEST(LdtkMap, ReadsLevelsLayersTilesEntitiesAndExternalLevels) {
    khy::LdtkProject p;
    std::string error;
    ASSERT_TRUE(khy::loadLdtk("game/levels.ldtk", memoryReader({ { "game/levels.ldtk", kProject }, { "game/project/Level_1.ldtkl", kLevel1 } }), p, error)) << error;
    EXPECT_EQ(p.defaultGridSize, 16);
    ASSERT_EQ(p.tilesets.size(), 1u);
    EXPECT_EQ(p.tilesets[0].image.generic_string(), "game/art/cave.png");
    EXPECT_EQ(p.tilesets[0].tags.at(5)[0], "Shiny");
    EXPECT_EQ(p.tilesets[0].data.at(5), "gem");
    ASSERT_EQ(p.levels.size(), 2u);
    const khy::LdtkLevel& l0 = p.levels[0];
    EXPECT_EQ(l0.fields.at("music").text, "cave.ogg");
    ASSERT_TRUE(l0.background.has_value());
    // Bottom first: Collisions, Decor, Things.
    ASSERT_EQ(l0.layers.size(), 3u);
    EXPECT_EQ(l0.layers[0].identifier, "Collisions");
    EXPECT_EQ(l0.layers[0].kind, khy::LdtkLayer::Kind::IntGrid);
    EXPECT_EQ(l0.layers[0].intGrid[8], 1);
    EXPECT_EQ(l0.layers[0].intGridNames.at(3), "ramp_up");
    EXPECT_EQ(l0.layers[0].tiles.size(), 3u);
    EXPECT_EQ(l0.layers[0].tiles[1].flip, 1);
    EXPECT_FLOAT_EQ(l0.layers[1].opacity, 0.5f);
    const khy::LdtkEntity& player = l0.layers[2].entities.at(0);
    EXPECT_EQ(player.identifier, "Player");
    EXPECT_EQ(player.tileId, 5); // (16, 16) in a 4-wide sheet of 16-pixel tiles
    EXPECT_EQ(player.fields.at("hp").number, 3.0);
    EXPECT_TRUE(player.fields.at("boss").flag);
    EXPECT_EQ(khy::test::must(player.fields.at("target").point), glm::ivec2(3, 0));
    EXPECT_EQ(player.fields.at("friends").items.size(), 2u);
    EXPECT_EQ(player.fields.at("door").text, "door-1");
    EXPECT_TRUE(player.fields.at("key").null);
    // The level saved in its own file.
    EXPECT_EQ(p.levels[1].layers.at(0).intGrid[2], 1);
    EXPECT_TRUE(p.levels[1].fields.at("dark").flag);

    // What it can't read, it says.
    EXPECT_FALSE(khy::loadLdtk("x.ldtk", memoryReader({ { "x.ldtk", "{ nope" } }), p, error));
    EXPECT_NE(error.find("JSON"), std::string::npos);
    EXPECT_FALSE(khy::loadLdtk("x.ldtk", memoryReader({ { "x.ldtk", "{}" } }), p, error));
    EXPECT_FALSE(khy::loadLdtk("game/levels.ldtk", memoryReader({ { "game/levels.ldtk", kProject } }), p, error));
    EXPECT_NE(error.find("Level_1.ldtkl"), std::string::npos);
}

class TwoDLdtk : public ::testing::Test {
protected:
    std::filesystem::path dir;
    void SetUp() override {
        dir = khy_test::tempRoot() / ("khy_ldtk_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) + "_" +
                                                      ::testing::UnitTest::GetInstance()->current_test_info()->name());
        std::filesystem::create_directories(dir / "art");
        std::filesystem::create_directories(dir / "project");
        std::ofstream(dir / "levels.ldtk", std::ios::binary) << kProject;
        std::ofstream(dir / "project" / "Level_1.ldtkl", std::ios::binary) << kLevel1;
        std::ofstream(dir / "art" / "cave.png", std::ios::binary) << "not drawn in tests";
        std::ofstream(dir / "art" / "cave_n.png", std::ios::binary) << "not drawn in tests";
    }
    void TearDown() override {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

TEST_F(TwoDLdtk, LuaLoadsALevelItsCollisionAndItsEntities) {
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.searchDirs = { dir };
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        level, why = twod.ldtk("levels.ldtk", { tile = 1, passable = { "water" } })
        assert(level, why)
        assert(level.level == "Level_0" and #level.levels == 2 and level.levels[2] == "Level_1")
        assert(level.width == 4 and level.height == 3 and level.tile == 1)
        assert(level.props.music == "cave.ogg")
        assert(math.abs(level.background[3] - 0.0513) < 1e-3) -- #203040 as linear light
        local walls = level.layers.Collisions.maps
        assert(#walls == 3, #walls) -- the collision grid, then its auto-tiles two deep
        assert(twod.tile(walls[1], 0, 0) == 1 and twod.tile(walls[1], 3, 0) == 3 and twod.tile(walls[1], 1, 1) == 2)
        assert(twod.tile(walls[2], 0, 0) == 1 and twod.tile(walls[3], 0, 0) == 2 and twod.tile(walls[3], 1, 0) == 0)
        assert(#level.layers.Decor.maps == 1 and twod.tile(level.layers.Decor.maps[1], 1, 2) == 6)
        local p = level.objects[1]
        assert(p.name == "Player" and p.iid == "p-1" and p.tags[1] == "hero")
        assert(math.abs(p.pos.x - 0.5) < 1e-5 and math.abs(p.pos.y - 1.5) < 1e-5, p.pos.y)
        assert(math.abs(p.size.x - 1) < 1e-5)
        assert(p.atlas == "levels.ldtk:Cave" and p.frame == 5)
        assert(p.props.hp == 3 and p.props.boss == true and p.props.door == "door-1" and p.props.key == nil)
        assert(p.props.friends[2] == "b")
        assert(math.abs(p.props.target.x - 3.5) < 1e-5 and math.abs(p.props.target.y - 2.5) < 1e-5)
        -- The ramp: a ray down at x = 3.5 meets its line half a tile up.
        local hit = twod.ray(Vec(3.5, 2.9), Vec(0, -1), 5)
        assert(hit and math.abs(hit.y - 0.5) < 1e-3, hit and hit.y)
        -- Water is passable: a ray down through it at x = 3.5 from the top starts inside it and isn't stopped there.
        hit = twod.ray(Vec(3.5, 3.5), Vec(0, -1), 5)
        assert(hit and hit.y < 1, hit and hit.y)
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    // A body lands on the platform (one-way: it fell onto it from above).
    ASSERT_TRUE(vm.runString("hero = twod.body { pos = Vec(1.5, 2.6), size = Vec(0.5, 0.5) }", "game.lua"));
    for (int i = 0; i < 60; ++i) td.fixedUpdate(1.0f / 60.0f);
    ASSERT_TRUE(vm.runString("local x, y = twod.position(hero); assert(math.abs(y - 2.25) < 0.02, y)", "game.lua"))
        << (vm.errors().empty() ? std::string() : vm.errors().back().message);
}

TEST_F(TwoDLdtk, OtherLevelsByNameAndWhatItRefuses) {
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.searchDirs = { dir };
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        local l1 = assert(twod.ldtk("levels.ldtk", { level = "Level_1", origin = Vec(10, 0) }))
        assert(l1.level == "Level_1" and l1.props.dark == true and l1.width == 2)
        assert(twod.tile(l1.layers.Collisions.maps[1], 0, 0) == 1)
        assert(l1.worldPos.x == 4)
        local none, why = twod.ldtk("levels.ldtk", { level = "Nope" })
        assert(none == nil and why:find("Nope"))
        none, why = twod.ldtk("levels.ldtk", { level = 3 })
        assert(none == nil and why:find("no level 3"))
        none, why = twod.ldtk("missing.ldtk")
        assert(none == nil and why:find("missing.ldtk"))
        assert(not pcall(twod.ldtk, "../levels.ldtk"))
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    // A tileset image outside the game's folder is refused before anything is made.
    std::string text = kProject;
    text.replace(text.find("art/cave.png"), 12, "../cave.png");
    std::ofstream(dir / "outside.ldtk", std::ios::binary) << text;
    ASSERT_TRUE(vm.runString(R"(
        local none, why = twod.ldtk("outside.ldtk")
        assert(none == nil and why:find("Cave"), why)
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
}
