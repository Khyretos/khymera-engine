// ENG-F19: Tiled maps (khy/TiledMap.h) and twod.tiled (khy::ScriptTwoD).

#include "khy/ScriptTwoD.h"
#include "khy/ScriptVM.h"
#include "khy/TiledMap.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <system_error>
#include <vector>
#include "TestOptional.h"

namespace {

// The same 4 x 3 map, three ways: a floor of tile 1, a ramp (2), a one-way
// ledge (3) flipped left-right, an animated tile (4); the top row empty.
const std::vector<uint32_t> kGids = { 0, 0, 0, 0, 0, 2, 3 | khy::kTiledFlipH, 4, 1, 1, 1, 1 };

const char* kTsx = R"(<?xml version="1.0" encoding="UTF-8"?>
<!-- made in Tiled 1.11 -->
<tileset version="1.10" tiledversion="1.11.0" name="ground &amp; ramps" tilewidth="16" tileheight="16" spacing="1" margin="1" tilecount="8" columns="4">
 <properties><property name="smooth" type="bool" value="false"/></properties>
 <image source="tiles.png" width="69" height="35"/>
 <tile id="0"><properties><property name="solid" type="bool" value="true"/></properties></tile>
 <tile id="1"><properties><property name="slope" value="0,1"/></properties></tile>
 <tile id="2"><properties><property name="oneway" type="bool" value="true"/></properties></tile>
 <tile id="3"><animation><frame tileid="3" duration="100"/><frame tileid="4" duration="300"/></animation></tile>
</tileset>
)";

const char* kTmxCsv = R"(<?xml version="1.0" encoding="UTF-8"?>
<map version="1.10" orientation="orthogonal" renderorder="right-down" width="4" height="3" tilewidth="16" tileheight="16" infinite="0" backgroundcolor="#203040">
 <properties>
  <property name="music" value="cave.ogg"/>
  <property name="gravity" type="float" value="-25.5"/>
 </properties>
 <tileset firstgid="1" source="ground.tsx"/>
 <group name="world" offsetx="16" offsety="0">
  <layer id="1" name="ground" width="4" height="3">
   <data encoding="csv">
0,0,0,0,
0,2,2147483651,4,
1,1,1,1
</data>
  </layer>
 </group>
 <layer id="2" name="far hills" width="4" height="3" parallaxx="0.3" opacity="0.5" visible="0">
  <data encoding="base64">AAAAAAAAAAAAAAAAAAAAAAAAAAACAAAAAwAAgAQAAAABAAAAAQAAAAEAAAABAAAA</data>
 </layer>
 <objectgroup id="3" name="things">
  <object id="7" name="start" type="spawn" x="8" y="24"><point/></object>
  <object id="8" name="door" class="exit" x="32" y="0" width="16" height="32"><properties><property name="to" value="level2"/><property name="locked" type="bool" value="true"/></properties></object>
  <object id="9" name="lift" x="0" y="0"><polyline points="0,0 32,0 32,-16"/></object>
  <object id="10" gid="2147483652" x="0" y="48" width="16" height="16"/>
 </objectgroup>
</map>
)";

std::string tmjBase64(const std::string& compression, const std::string& data) {
    return R"({ "type": "map", "orientation": "orthogonal", "width": 4, "height": 3, "tilewidth": 16, "tileheight": 16, "infinite": false,
  "tilesets": [ { "firstgid": 1, "source": "ground.tsx" } ],
  "layers": [ { "type": "tilelayer", "name": "ground", "width": 4, "height": 3, "encoding": "base64", "compression": ")" +
           compression + R"(", "data": ")" + data + R"(" } ] })";
}

const char* kTmjInfinite = R"({ "type": "map", "orientation": "orthogonal", "width": 4, "height": 3, "tilewidth": 16, "tileheight": 16, "infinite": true,
  "properties": [ { "name": "boss", "type": "bool", "value": true }, { "name": "lives", "type": "int", "value": 3 } ],
  "tilesets": [ { "firstgid": 1, "name": "inline", "image": "tiles.png", "imagewidth": 64, "imageheight": 32,
                  "tilewidth": 16, "tileheight": 16, "tilecount": 8, "columns": 4,
                  "tiles": [ { "id": 0, "properties": [ { "name": "solid", "type": "bool", "value": true } ] } ] } ],
  "layers": [ { "type": "tilelayer", "name": "ground", "startx": -16, "starty": -16,
                "chunks": [ { "x": -16, "y": 0, "width": 2, "height": 1, "data": [1, 1] },
                            { "x": 0, "y": -16, "width": 1, "height": 2, "data": [1, 0] } ] },
              { "type": "group", "name": "g", "layers": [ { "type": "objectgroup", "name": "o", "objects": [
                  { "id": 1, "name": "p", "x": 0, "y": 0, "point": true } ] } ] } ] })";

std::map<std::string, std::string> files() {
    return { { "ground.tsx", kTsx }, { "level.tmx", kTmxCsv }, { "plain.tmj", tmjBase64("", "AAAAAAAAAAAAAAAAAAAAAAAAAAACAAAAAwAAgAQAAAABAAAAAQAAAAEAAAABAAAA") },
             { "zlib.tmj", tmjBase64("zlib", "eJxjYMAETEDMzMDQwAKkGdEwAAuoAI4=") }, { "gzip.tmj", tmjBase64("gzip", "H4sIAAAAAAAC/2NgwARMQMzMwNDAAqQZ0TAAeCx4lDAAAAA=") },
             { "zstd.tmj", tmjBase64("zstd", "KLUv") }, { "endless.tmj", kTmjInfinite } };
}

khy::TiledReader memory() {
    return [](const std::filesystem::path& p) -> std::optional<std::string> {
        const auto all = files();
        const auto it = all.find(p.filename().string());
        if (it == all.end()) return std::nullopt;
        return it->second;
    };
}

} // namespace

TEST(TiledMap, ReadsTmxWithAnExternalTilesetCsvGroupsAndObjects) {
    khy::TiledMap map;
    std::string error;
    ASSERT_TRUE(khy::loadTiledMap("game/level.tmx", memory(), map, error)) << error;
    EXPECT_EQ(map.width, 4);
    EXPECT_EQ(map.tileWidth, 16);
    ASSERT_TRUE(map.background.has_value());
    EXPECT_NEAR(khy::test::must(map.background).g, 0x30 / 255.0f, 1e-6f);
    EXPECT_EQ(map.properties.at("music").value, "cave.ogg");
    EXPECT_DOUBLE_EQ(map.properties.at("gravity").asNumber(), -25.5);
    ASSERT_EQ(map.tilesets.size(), 1u);
    const khy::TiledTileset& ts = map.tilesets[0];
    EXPECT_EQ(ts.name, "ground & ramps"); // entities decoded
    EXPECT_EQ(ts.image, std::filesystem::path("game/tiles.png"));
    EXPECT_EQ(ts.spacing, 1);
    EXPECT_EQ(ts.margin, 1);
    EXPECT_TRUE(ts.tiles.at(0).properties.at("solid").asBool());
    EXPECT_EQ(ts.tiles.at(1).properties.at("slope").value, "0,1");
    ASSERT_EQ(ts.tiles.at(3).animation.size(), 2u);
    EXPECT_EQ(ts.tiles.at(3).animation[1].ms, 300);
    ASSERT_EQ(map.layers.size(), 3u);
    const khy::TiledLayer& ground = map.layers[0];
    EXPECT_EQ(ground.name, "ground");
    EXPECT_EQ(ground.gids, kGids);
    EXPECT_EQ(ground.offset, glm::vec2(16.0f, 0.0f)); // from its group
    const khy::TiledLayer& hills = map.layers[1];
    EXPECT_EQ(hills.gids, kGids); // base64, no compression
    EXPECT_FLOAT_EQ(hills.parallax.x, 0.3f);
    EXPECT_FLOAT_EQ(hills.opacity, 0.5f);
    EXPECT_FALSE(hills.visible);
    const khy::TiledLayer& things = map.layers[2];
    ASSERT_EQ(things.kind, khy::TiledLayer::Kind::Objects);
    ASSERT_EQ(things.objects.size(), 4u);
    EXPECT_TRUE(things.objects[0].point);
    EXPECT_EQ(things.objects[0].type, "spawn");
    EXPECT_EQ(things.objects[1].type, "exit"); // Tiled 1.9's "class"
    EXPECT_TRUE(things.objects[1].properties.at("locked").asBool());
    ASSERT_EQ(things.objects[2].polyline.size(), 3u);
    EXPECT_EQ(things.objects[2].polyline[2], glm::vec2(32.0f, -16.0f));
    EXPECT_EQ(things.objects[3].gid, 4u | khy::kTiledFlipH);
    EXPECT_EQ(map.tilesetFor(things.objects[3].gid), &ts);
}

TEST(TiledMap, ReadsBase64ZlibAndGzipLayersAndSaysWhatItCant) {
    for (const char* name : { "plain.tmj", "zlib.tmj", "gzip.tmj" }) {
        khy::TiledMap map;
        std::string error;
        ASSERT_TRUE(khy::loadTiledMap(name, memory(), map, error)) << name << ": " << error;
        ASSERT_EQ(map.layers.size(), 1u);
        EXPECT_EQ(map.layers[0].gids, kGids) << name;
        EXPECT_EQ(map.tilesets[0].name, "ground & ramps") << name; // an XML tileset under a JSON map
    }
    khy::TiledMap map;
    std::string error;
    EXPECT_FALSE(khy::loadTiledMap("zstd.tmj", memory(), map, error));
    EXPECT_NE(error.find("zstd"), std::string::npos) << error;
    EXPECT_FALSE(khy::loadTiledMap("missing.tmx", memory(), map, error));
    const khy::TiledReader broken = [](const std::filesystem::path&) -> std::optional<std::string> { return std::string("<map><layer></map>"); };
    EXPECT_FALSE(khy::loadTiledMap("broken.tmx", broken, map, error));
    EXPECT_NE(error.find("line 1"), std::string::npos) << error;
    const khy::TiledReader iso = [](const std::filesystem::path&) -> std::optional<std::string> {
        return std::string(R"(<map orientation="isometric" width="1" height="1" tilewidth="16" tileheight="8"/>)");
    };
    const khy::TiledReader hex = [](const std::filesystem::path&) -> std::optional<std::string> {
        return std::string(R"(<map orientation="hexagonal" width="1" height="1" tilewidth="16" tileheight="8"/>)");
    };
    EXPECT_FALSE(khy::loadTiledMap("hex.tmx", hex, map, error));
    EXPECT_NE(error.find("isometric"), std::string::npos) << error;
    ASSERT_TRUE(khy::loadTiledMap("iso.tmx", iso, map, error)) << error;
    EXPECT_EQ(map.orientation, "isometric");
}

TEST(TiledMap, InfiniteMapsJoinTheirChunks) {
    khy::TiledMap map;
    std::string error;
    ASSERT_TRUE(khy::loadTiledMap("endless.tmj", memory(), map, error)) << error;
    EXPECT_TRUE(map.infinite);
    const khy::TiledLayer& l = map.layers[0];
    EXPECT_EQ(l.x, -16);
    EXPECT_EQ(l.y, -16);
    EXPECT_EQ(l.width, 17);
    EXPECT_EQ(l.height, 17);
    EXPECT_EQ(l.gids[0 * 17 + 16], 1u);  // chunk 2 at (0, -16)
    EXPECT_EQ(l.gids[16 * 17 + 0], 1u);  // chunk 1 at (-16, 0)
    EXPECT_EQ(l.gids[16 * 17 + 1], 1u);
    EXPECT_EQ(map.x, -16);
    EXPECT_EQ(map.width, 17);
    EXPECT_TRUE(map.properties.at("boss").asBool());
    EXPECT_DOUBLE_EQ(map.properties.at("lives").asNumber(), 3.0);
    ASSERT_EQ(map.layers.size(), 2u); // the group's object layer, flattened
    EXPECT_TRUE(map.layers[1].objects[0].point);
}

// twod.tiled: a map on disk in the game's folder, without drawing.
class TwoDTiled : public ::testing::Test {
protected:
    std::filesystem::path dir;
    void SetUp() override {
        dir = std::filesystem::temp_directory_path() / ("khy_tiled_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) + "_" +
                                                      ::testing::UnitTest::GetInstance()->current_test_info()->name());
        std::filesystem::create_directories(dir);
        for (const auto& [name, text] : files()) std::ofstream(dir / name, std::ios::binary) << text;
        std::ofstream(dir / "tiles.png", std::ios::binary) << "not drawn in tests";
    }
    void TearDown() override {
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
    }
};

TEST_F(TwoDTiled, LuaLoadsTheMapItsCollisionAndItsObjects) {
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.searchDirs = { dir };
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        level, why = twod.tiled("level.tmx", { tile = 1 })
        assert(level, why)
        assert(level.width == 4 and level.height == 3 and level.tile == 1)
        assert(level.props.music == "cave.ogg" and level.props.gravity == -25.5)
        assert(#level.maps == 2, #level.maps)              -- ground, far hills
        assert(#level.layers.ground.maps == 1)
        -- #203040 is sRGB: blue 0x40 is 0.251 as written, 0.0513 as linear light
        assert(math.abs(level.background[3] - 0.0513) < 1e-3, level.background[3])
        local by = {}
        for _, o in ipairs(level.objects) do by[o.name ~= "" and o.name or o.id] = o end
        assert(by.start.point and by.start.type == "spawn")
        -- start: (8, 24) px = (0.5, 1.5) tiles from the top-left; the map is 3 high
        assert(math.abs(by.start.pos.x - 0.5) < 1e-5 and math.abs(by.start.pos.y - 1.5) < 1e-5)
        -- door: 16 x 32 px at (32, 0): its centre (2.5, 2)
        assert(math.abs(by.door.pos.x - 2.5) < 1e-5 and math.abs(by.door.pos.y - 2) < 1e-5, by.door.pos.y)
        assert(by.door.props.locked == true and by.door.props.to == "level2" and by.door.type == "exit")
        assert(math.abs(by.lift.polyline[3].y - 4) < 1e-5)  -- (32, -16) px: above the map's top
        assert(by[10].frame == 3 and by[10].flip == true and by[10].atlas == "level.tmx:ground & ramps")
        -- the tile object's bottom-left is (0, 48) px = the map's bottom-left corner
        assert(math.abs(by[10].pos.x - 0.5) < 1e-5 and math.abs(by[10].pos.y - 0.5) < 1e-5)
        hero = twod.body { pos = Vec(1.5, 2.5), size = Vec(0.8, 0.8) }
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    // The ground layer is shifted a tile right by its group; the floor is its bottom row.
    for (int i = 0; i < 90; ++i) td.fixedUpdate(1.0f / 60.0f);
    const khy::Body2D& b = td.world().bodies().front();
    EXPECT_TRUE(b.onGround);
    EXPECT_NEAR(b.position.y - b.half.y, 1.0f, 1e-3f);
    // What is drawn: the hidden layer isn't; the flipped ledge and the animation are.
    std::vector<khy::ScriptTwoD::Quad> quads;
    td.buildQuads(1.0f, quads);
    ASSERT_EQ(quads.size(), 7u); // 4 floor, the ramp, the ledge, the animated tile
    int flipped = 0;
    for (const auto& q : quads) flipped += q.flip == 1;
    EXPECT_EQ(flipped, 1);
    // Cells come out of an atlas with a 1 px margin and spacing: cell 0 is (1, 1)-(17, 17) of 69 x 35.
    EXPECT_NEAR(quads[0].uv.x, 1.0f / 69.0f, 1e-6f);
    EXPECT_NEAR(quads[0].uv.w, 17.0f / 35.0f, 1e-6f);
    const glm::vec4 frameA = quads.back().uv;
    td.update(0.15f); // past the first frame's 100 ms
    td.buildQuads(1.0f, quads);
    EXPECT_NE(quads.back().uv, frameA);
    td.release("game.lua");
    td.buildQuads(1.0f, quads);
    EXPECT_TRUE(quads.empty());
}

TEST_F(TwoDTiled, MapsStayInsideTheGamesFolder) {
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.searchDirs = { dir };
    td.bind(vm);
    std::ofstream(dir / "escape.tmx") << R"(<map orientation="orthogonal" width="1" height="1" tilewidth="16" tileheight="16"><tileset firstgid="1" source="../../etc/passwd.tsx"/></map>)";
    ASSERT_TRUE(vm.runString(R"(
        local m, why = twod.tiled("escape.tmx")
        assert(m == nil and why:find("can't read tileset"), why)
        local n, why2 = twod.tiled("nope.tmx")
        assert(n == nil and why2:find("no map"), why2)
        assert(not pcall(twod.tiled, "../x.tmx"))
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
}

// An isometric map: diamonds 32 x 16 px (a unit wide), tiles 32 x 32 px standing on them.
TEST(TwoDIsometric, DiamondsAreDrawnFromTheTopRowAndObjectsFollow) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("khy_iso_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
    fs::create_directories(dir);
    std::ofstream(dir / "tiles.png", std::ios::binary) << "not drawn in tests";
    std::ofstream(dir / "iso.tmx") << R"(<map orientation="isometric" width="2" height="2" tilewidth="32" tileheight="16">
 <tileset firstgid="1" name="blocks" tilewidth="32" tileheight="32" tilecount="1" columns="1"><image source="tiles.png" width="32" height="32"/></tileset>
 <layer name="floor" width="2" height="2"><data encoding="csv">1,1,1,1</data></layer>
 <objectgroup name="things"><object id="1" name="spot" x="16" y="16"><point/></object></objectgroup>
</map>)";
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.searchDirs = { dir };
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        level, why = twod.tiled("iso.tmx", { tile = 1 })
        assert(level, why)
        -- the object at (16, 16) is one cell down and across (a cell is 16): the picture's pixel (32, 16)
        local spot = level.objects[1].pos
        assert(math.abs(spot.x - 1.0) < 1e-5 and math.abs(spot.y - 0.5) < 1e-5, spot.x .. "," .. spot.y)
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    std::vector<khy::ScriptTwoD::Quad> quads;
    td.buildQuads(1.0f, quads);
    ASSERT_EQ(quads.size(), 4u);
    // The top diamond first: its picture is a unit wide and tall, on the diamond's bottom edge (half a unit above the map's bottom).
    EXPECT_NEAR(quads[0].corners[0].x, 0.5f, 1e-5f);
    EXPECT_NEAR(quads[0].corners[0].y, 0.5f, 1e-5f);
    EXPECT_NEAR(quads[0].corners[2].y, 1.5f, 1e-5f);
    EXPECT_NEAR(quads[1].corners[0].x, 1.0f, 1e-5f) << "the next cell of the row is half a diamond right and down";
    EXPECT_NEAR(quads[1].corners[0].y, 0.25f, 1e-5f);
    EXPECT_NEAR(quads[3].corners[0].x, 0.5f, 1e-5f) << "the nearest one is last, so it covers the rest";
    EXPECT_NEAR(quads[3].corners[0].y, 0.0f, 1e-5f);
    std::error_code ec;
    fs::remove_all(dir, ec);
}

// Collision on an isometric map follows the drawn diamonds: rigid bodies and the light edges use them, characters (which step through
// grid cells) do not. A layer with `solid = true` collides; the grid itself is not turned.
TEST(TwoDIsometric, SolidDiamondsAreShapesAtThePicturesPlace) {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("khy_isosolid_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
    fs::create_directories(dir);
    std::ofstream(dir / "tiles.png", std::ios::binary) << "not drawn in tests";
    std::ofstream(dir / "iso.tmx") << R"(<map orientation="isometric" width="2" height="2" tilewidth="32" tileheight="16">
 <tileset firstgid="1" name="blocks" tilewidth="32" tileheight="32" tilecount="1" columns="1"><image source="tiles.png" width="32" height="32"/></tileset>
 <layer name="walls" width="2" height="2"><properties><property name="solid" type="bool" value="true"/></properties><data encoding="csv">1,0,0,0</data></layer>
 <layer name="floor" width="2" height="2"><data encoding="csv">1,1,1,1</data></layer>
</map>)";
    khy::ScriptVM vm;
    khy::ScriptTwoD td(nullptr);
    td.searchDirs = { dir };
    td.bind(vm);
    ASSERT_TRUE(vm.runString(R"(level, why = twod.tiled("iso.tmx", { tile = 1 }); assert(level, why))", "game.lua"))
        << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    const std::vector<const khy::Tilemap*> rigid = td.rigidMaps();
    ASSERT_EQ(rigid.size(), 1u) << "only the walls layer collides";
    EXPECT_TRUE(td.collisionMaps().empty()) << "characters step through grid cells: not through diamonds";
    const khy::Tilemap& walls = *rigid[0];
    ASSERT_TRUE(walls.isometric());
    EXPECT_TRUE(walls.solidBoxes().empty());
    const std::vector<khy::Tilemap::Shape> shapes = walls.solidShapes();
    ASSERT_EQ(shapes.size(), 1u) << "one solid cell, one diamond";
    // Tiled's first cell (column 0, row 0) of a 2 x 2 map is the diamond at pixels left 16, top 0: its corners are the middles of
    // its 32 x 16 box (a unit wide, half a unit tall, y up from the map's bottom: the picture is 2 diamonds tall).
    const auto& p = shapes[0].points;
    ASSERT_EQ(p.size(), 4u);
    EXPECT_NEAR(p[0].x, 0.5f, 1e-5f);
    EXPECT_NEAR(p[0].y, 0.75f, 1e-5f) << "left corner";
    EXPECT_NEAR(p[1].x, 1.0f, 1e-5f);
    EXPECT_NEAR(p[1].y, 0.5f, 1e-5f) << "bottom corner";
    EXPECT_NEAR(p[2].x, 1.5f, 1e-5f);
    EXPECT_NEAR(p[3].y, 1.0f, 1e-5f) << "top corner";
    // Counter-clockwise: the area is positive.
    float area = 0.0f;
    for (size_t i = 0; i < 4; ++i) area += p[i].x * p[(i + 1) % 4].y - p[(i + 1) % 4].x * p[i].y;
    EXPECT_GT(area, 0.0f);
    EXPECT_NEAR(area * 0.5f, 0.25f, 1e-5f) << "a 1 x 0.5 diamond";
    std::error_code ec;
    fs::remove_all(dir, ec);
}
