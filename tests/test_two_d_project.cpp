// Project tilemaps (ScriptTwoDProject.cpp): the 2D panel's Tile picture and New tilemap, kept in twod_project.json.

#include "TestEnv.h"
#include "khy/Parse.h"
#include "khy/ScriptTwoD.h"
#include "khy/ScriptVM.h"
#include "khy/modules/EditorModule.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

// A project folder in the temp folder: <root>/scripts and <root>/assets/tiles.bmp, 128 x 64 pixels (a BMP: no library needed to write it).
struct Project {
    fs::path root;
    Project() {
        root = khy_test::tempRoot() / ("khy_twod_project_" + std::to_string(reinterpret_cast<uintptr_t>(this)));
        fs::remove_all(root);
        fs::create_directories(root / "scripts");
        fs::create_directories(root / "assets");
        writeBmp(root / "assets" / "tiles.bmp", 128, 64);
        writeBmp(root / "assets" / "tiny.bmp", 8, 8);
    }
    ~Project() { fs::remove_all(root); }
    static void writeBmp(const fs::path& path, int w, int h) {
        const int rowBytes = (w * 3 + 3) & ~3;
        const uint32_t size = 54 + uint32_t(rowBytes * h);
        std::vector<unsigned char> b(size, 0);
        auto put32 = [&](size_t at, uint32_t v) {
            for (int i = 0; i < 4; ++i) b[at + size_t(i)] = (v >> (8 * i)) & 255;
        };
        b[0] = 'B';
        b[1] = 'M';
        put32(2, size);
        put32(10, 54);
        put32(14, 40);
        put32(18, uint32_t(w));
        put32(22, uint32_t(h));
        b[26] = 1;
        b[28] = 24;
        for (size_t i = 54; i < b.size(); ++i) b[i] = 200;
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), std::streamsize(b.size()));
    }
    void attach(khy::ScriptTwoD& t) const { t.searchDirs = { root / "scripts" }; }
};

} // namespace

TEST(TwoDProject, ProjectFolderIsTheParentOfScripts) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    EXPECT_EQ(t.projectFolder(), p.root);
    EXPECT_EQ(t.projectFile(), p.root / "twod_project.json");
}

TEST(TwoDProject, AtlasIsCutIntoTiles) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("dungeon", "assets/tiles.bmp", 32, &err)) << err;
    ASSERT_EQ(t.projectAtlases().size(), 1u);
    const int id = t.addProjectMap("level", "dungeon", 10, 6, 1.0f, &err);
    ASSERT_GE(id, 0) << err;
    const auto infos = t.mapInfos();
    ASSERT_EQ(infos.size(), 1u);
    EXPECT_EQ(infos[0].columns, 4); // 128 / 32
    EXPECT_EQ(infos[0].rows, 2);    // 64 / 32
    EXPECT_EQ(infos[0].width, 10);
    EXPECT_EQ(infos[0].height, 6);
    EXPECT_EQ(infos[0].atlas, "dungeon");
    EXPECT_EQ(t.projectMapName(id), "level");
}

TEST(TwoDProject, BadAnswersSayWhy) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    EXPECT_FALSE(t.addProjectAtlas("", "assets/tiles.bmp", 32, &err));
    EXPECT_NE(err.find("name"), std::string::npos);
    EXPECT_FALSE(t.addProjectAtlas("a", "assets/nothing.png", 32, &err));
    EXPECT_NE(err.find("no picture"), std::string::npos);
    EXPECT_FALSE(t.addProjectAtlas("a", "../outside.png", 32, &err));
    EXPECT_NE(err.find("inside"), std::string::npos);
    EXPECT_FALSE(t.addProjectAtlas("a", "assets/tiles.bmp", 0, &err));
    EXPECT_FALSE(t.addProjectAtlas("a", "assets/tiny.bmp", 16, &err)); // smaller than one tile
    EXPECT_NE(err.find("smaller"), std::string::npos);
    EXPECT_EQ(t.addProjectMap("m", "nope", 4, 4, 1.0f, &err), -1);
    EXPECT_NE(err.find("tile picture"), std::string::npos);
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    EXPECT_EQ(t.addProjectMap("m", "a", 0, 4, 1.0f, &err), -1);
    EXPECT_EQ(t.addProjectMap("m", "a", 513, 4, 1.0f, &err), -1);
    EXPECT_EQ(t.addProjectMap("m", "a", 4, 4, 0.0f, &err), -1);
    EXPECT_EQ(t.addProjectMap("bad/name", "a", 4, 4, 1.0f, &err), -1);
    ASSERT_GE(t.addProjectMap("m", "a", 4, 4, 1.0f, &err), 0);
    EXPECT_EQ(t.addProjectMap("m", "a", 4, 4, 1.0f, &err), -1); // the name is taken
    EXPECT_NE(err.find("already"), std::string::npos);
}

TEST(TwoDProject, SavedProjectComesBackTileForTile) {
    Project p;
    std::string err;
    {
        khy::ScriptTwoD t(nullptr);
        p.attach(t);
        ASSERT_TRUE(t.addProjectAtlas("dungeon", "assets/tiles.bmp", 32, &err)) << err;
        const int id = t.addProjectMap("level", "dungeon", 5, 4, 2.0f, &err);
        ASSERT_GE(id, 0) << err;
        khy::Tilemap* m = t.editableMap(id);
        ASSERT_NE(m, nullptr);
        m->set(0, 0, 3);
        m->set(4, 3, 7);
        m->setSolid(3, false);
        ASSERT_TRUE(t.saveProject(nullptr, &err)) << err;
    }
    khy::ScriptTwoD again(nullptr);
    p.attach(again);
    ASSERT_TRUE(again.loadProject(&err)) << err;
    ASSERT_EQ(again.projectAtlases().size(), 1u);
    EXPECT_EQ(again.projectAtlases()[0].image, "assets/tiles.bmp");
    EXPECT_EQ(again.projectAtlases()[0].tile, 32);
    const auto infos = again.mapInfos();
    ASSERT_EQ(infos.size(), 1u);
    EXPECT_EQ(infos[0].width, 5);
    EXPECT_EQ(infos[0].height, 4);
    EXPECT_FLOAT_EQ(infos[0].tileSize, 2.0f);
    khy::Tilemap* m = again.editableMap(infos[0].id);
    ASSERT_NE(m, nullptr);
    EXPECT_EQ(m->at(0, 0), 3);
    EXPECT_EQ(m->at(4, 3), 7);
    EXPECT_EQ(m->at(1, 1), 0);
    EXPECT_FALSE(m->solid(3));
    EXPECT_TRUE(m->solid(7));
}

TEST(TwoDProject, UndoTakesAMapAndAnAtlasAway) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    const int id = t.addProjectMap("m", "a", 4, 4, 1.0f, &err);
    ASSERT_GE(id, 0);
    EXPECT_FALSE(t.removeProjectAtlas("a")); // a tilemap still uses it
    EXPECT_TRUE(t.removeProjectMap(id));
    EXPECT_TRUE(t.mapInfos().empty());
    EXPECT_FALSE(t.removeProjectMap(id));
    EXPECT_TRUE(t.removeProjectAtlas("a"));
    EXPECT_TRUE(t.projectAtlases().empty());
}

TEST(TwoDProject, NoFileMeansNothingToLoad) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    EXPECT_TRUE(t.loadProject(&err));
    EXPECT_TRUE(t.mapInfos().empty());
}

// Row G1117: a tilemap without "tiles" read past the file's data.
TEST(TwoDProject, AFileWithAFieldGoneOrOfTheWrongKindIsNotACrash) {
    Project p;
    std::string err;
    {
        khy::ScriptTwoD t(nullptr);
        p.attach(t);
        ASSERT_TRUE(t.addProjectAtlas("dungeon", "assets/tiles.bmp", 32, &err)) << err;
        ASSERT_GE(t.addProjectMap("level", "dungeon", 5, 4, 2.0f, &err), 0) << err;
        ASSERT_TRUE(t.saveProject(nullptr, &err)) << err;
    }
    const fs::path file = p.root / "twod_project.json";
    nlohmann::json good;
    std::ifstream(file) >> good;
    ASSERT_TRUE(good.at("maps").at(0).contains("tiles"));
    const auto load = [&](const nlohmann::json& j) {
        std::ofstream(file) << j.dump();
        khy::ScriptTwoD t(nullptr);
        p.attach(t);
        EXPECT_NO_THROW((void)t.loadProject(&err)) << j.dump();
    };
    for (const char* list : { "maps", "atlases" })
        for (const auto& [key, value] : good.at(list).at(0).items()) {
            nlohmann::json j = good;
            j[list][0].erase(key);
            load(j);
            for (const nlohmann::json& wrong : { nlohmann::json(), nlohmann::json("x"), nlohmann::json(-1), nlohmann::json(1e300), nlohmann::json::array({ "x" }), nlohmann::json::object() }) {
                j[list][0][key] = wrong;
                load(j);
            }
        }
}

TEST(TwoDProject, ABadFileIsRefusedWithItsName) {
    Project p;
    std::ofstream(p.root / "twod_project.json") << "{\"format\": \"something-else\"}";
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    EXPECT_FALSE(t.loadProject(&err));
    EXPECT_NE(err.find("twod_project.json"), std::string::npos);
}

// ---- Project dungeons (G5)

namespace {
khy::ScriptTwoD::ProjectDungeon settings(int seed = 7) {
    khy::ScriptTwoD::ProjectDungeon d;
    d.seed = seed;
    d.rooms = 8;
    d.enemiesPerRoom = 2;
    d.coins = 5;
    d.floorTile = 3;
    d.wallTile = 9;
    return d;
}
} // namespace

TEST(TwoDDungeon, NeedsATilePictureAndTwoTiles) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    auto d = settings();
    EXPECT_FALSE(t.makeProjectDungeon(d, &err));
    EXPECT_NE(err.find("tile picture"), std::string::npos);
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    d.floorTile = d.wallTile = 3;
    EXPECT_FALSE(t.makeProjectDungeon(d, &err));
    EXPECT_NE(err.find("two different tiles"), std::string::npos);
}

TEST(TwoDDungeon, MakesWallsFloorEnemiesAndCoins) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto d = settings();
    ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
    ASSERT_GE(d.roomList.size(), 2u);
    ASSERT_EQ(t.mapInfos().size(), 1u);
    khy::Tilemap* map = t.editableMap(t.mapInfos()[0].id);
    ASSERT_NE(map, nullptr);
    EXPECT_EQ(map->width(), d.width);
    EXPECT_EQ(map->height(), d.height);
    EXPECT_TRUE(map->solid(9));
    EXPECT_FALSE(map->solid(3));
    // The start and the exit are on floor, in different rooms.
    EXPECT_EQ(map->at(d.start.x, d.start.y), 3);
    EXPECT_EQ(map->at(d.exit.x, d.exit.y), 3);
    EXPECT_NE(d.start, d.exit);
    // 2 enemies in every room but the first (the entrance), each on floor.
    EXPECT_EQ(d.enemies.size(), (d.roomList.size() - 1) * 2);
    for (const glm::ivec2& e : d.enemies) EXPECT_EQ(map->at(e.x, e.y), 3);
    // 5 coins on floor, on cells of their own.
    ASSERT_EQ(d.coinCells.size(), 5u);
    for (const glm::ivec2& c : d.coinCells) {
        EXPECT_EQ(map->at(c.x, c.y), 3);
        EXPECT_EQ(std::count(d.enemies.begin(), d.enemies.end(), c), 0);
    }
    // Every enemy and coin stands in a room.
    auto inRoom = [&](const glm::ivec2& c) {
        for (const auto& r : d.roomList)
            if (c.x >= r.x && c.x < r.x + r.w && c.y >= r.y && c.y < r.y + r.h) return true;
        return false;
    };
    for (const glm::ivec2& e : d.enemies) EXPECT_TRUE(inRoom(e));
    for (const glm::ivec2& c : d.coinCells) EXPECT_TRUE(inRoom(c));
}

TEST(TwoDDungeon, SameSeedSameDungeon) {
    Project p;
    std::string err;
    auto make = [&](int seed) {
        khy::ScriptTwoD t(nullptr);
        p.attach(t);
        EXPECT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
        auto d = settings(seed);
        EXPECT_TRUE(t.makeProjectDungeon(d, &err)) << err;
        return d;
    };
    const auto a = make(7), b = make(7), c = make(8);
    EXPECT_EQ(a.enemies, b.enemies);
    EXPECT_EQ(a.coinCells, b.coinCells);
    EXPECT_EQ(a.start, b.start);
    EXPECT_NE(a.enemies, c.enemies);
}

TEST(TwoDDungeon, SavedAndLoadedAgainAndUndone) {
    Project p;
    std::string err;
    khy::ScriptTwoD::ProjectDungeon d = settings();
    {
        khy::ScriptTwoD t(nullptr);
        p.attach(t);
        ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
        const auto before = t.snapshotProjectDungeon("dungeon");
        ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
        ASSERT_TRUE(t.saveProject(nullptr, &err)) << err;
        t.restoreProjectDungeon("dungeon", before); // undo: it goes away again
        EXPECT_TRUE(t.mapInfos().empty());
        EXPECT_TRUE(t.projectDungeons().empty());
    }
    khy::ScriptTwoD again(nullptr);
    p.attach(again);
    ASSERT_TRUE(again.loadProject(&err)) << err;
    ASSERT_EQ(again.projectDungeons().size(), 1u);
    const auto& l = again.projectDungeons()[0];
    EXPECT_EQ(l.enemies, d.enemies);
    EXPECT_EQ(l.coinCells, d.coinCells);
    EXPECT_EQ(l.start, d.start);
    EXPECT_EQ(l.exit, d.exit);
    ASSERT_EQ(l.roomList.size(), d.roomList.size());
    ASSERT_EQ(again.mapInfos().size(), 1u);
    khy::Tilemap* m = again.editableMap(again.mapInfos()[0].id);
    ASSERT_NE(m, nullptr);
    EXPECT_EQ(m->at(d.start.x, d.start.y), 3);
}

TEST(TwoDDungeon, MakingAgainKeepsOneMapAndReplacesTheDungeon) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto d = settings(1);
    ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
    auto e = settings(2);
    ASSERT_TRUE(t.makeProjectDungeon(e, &err)) << err;
    EXPECT_EQ(t.mapInfos().size(), 1u);
    ASSERT_EQ(t.projectDungeons().size(), 1u);
    EXPECT_EQ(t.projectDungeons()[0].seed, 2);
}

// ---- The views (G4)

TEST(TwoDDungeon, AViewThatIsNotOneIsRefused) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto d = settings();
    d.view = "sideways";
    EXPECT_FALSE(t.makeProjectDungeon(d, &err));
    EXPECT_NE(err.find("side-scroller"), std::string::npos);
}

TEST(TwoDDungeon, SideScrollerIsAWalkableRowOfChambers) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto d = settings();
    d.view = "side-scroller";
    ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
    EXPECT_TRUE(d.gravity);
    ASSERT_EQ(t.mapInfos().size(), 1u);
    const khy::Tilemap* map = t.editableMap(t.mapInfos()[0].id);
    ASSERT_NE(map, nullptr);
    EXPECT_GT(map->width(), map->height()); // a row of chambers
    auto solid = [&](int x, int y) { return x < 0 || y < 0 || x >= map->width() || y >= map->height() || map->solid(map->at(x, y)); };
    // Things stand: free cell, solid cell right below.
    auto stands = [&](const glm::ivec2& c) { return !solid(c.x, c.y) && solid(c.x, c.y - 1); };
    EXPECT_TRUE(stands(d.start));
    EXPECT_TRUE(stands(d.exit));
    EXPECT_GE(d.roomList.size(), 2u);
    EXPECT_EQ(d.enemies.size(), (d.roomList.size() - 1) * 2); // 2 in every chamber but the first
    for (const glm::ivec2& e : d.enemies) EXPECT_TRUE(stands(e)) << e.x << "," << e.y;
    EXPECT_EQ(d.coinCells.size(), 5u);
    for (const glm::ivec2& c : d.coinCells) EXPECT_TRUE(stands(c)) << c.x << "," << c.y;
    // The way along the floor is open from the start to the exit (flood fill over free cells).
    std::vector<char> seen(size_t(map->width()) * size_t(map->height()), 0);
    std::vector<glm::ivec2> todo{ d.start };
    seen[size_t(d.start.y) * size_t(map->width()) + size_t(d.start.x)] = 1;
    while (!todo.empty()) {
        const glm::ivec2 c = todo.back();
        todo.pop_back();
        for (const glm::ivec2 step : { glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) }) {
            const glm::ivec2 n = c + step;
            if (solid(n.x, n.y) || seen[size_t(n.y) * size_t(map->width()) + size_t(n.x)]) continue;
            seen[size_t(n.y) * size_t(map->width()) + size_t(n.x)] = 1;
            todo.push_back(n);
        }
    }
    EXPECT_TRUE(seen[size_t(d.exit.y) * size_t(map->width()) + size_t(d.exit.x)]);
}

TEST(TwoDDungeon, TheViewIsKeptWithTheDungeon) {
    Project p;
    std::string err;
    {
        khy::ScriptTwoD t(nullptr);
        p.attach(t);
        ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
        auto d = settings();
        d.view = "side-scroller";
        ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
        ASSERT_TRUE(t.saveProject(nullptr, &err)) << err;
    }
    khy::ScriptTwoD again(nullptr);
    p.attach(again);
    ASSERT_TRUE(again.loadProject(&err)) << err;
    ASSERT_EQ(again.projectDungeons().size(), 1u);
    EXPECT_EQ(again.projectDungeons()[0].view, "side-scroller");
    EXPECT_TRUE(again.projectDungeons()[0].gravity);
}

// ---- The isometric view and its collision grid (G12)

TEST(TwoDDungeon, IsometricKeepsAHiddenCollisionGridAndDrawsADiamondPicture) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto d = settings();
    d.view = "isometric";
    ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
    EXPECT_FALSE(d.gravity);
    const auto infos = t.mapInfos();
    ASSERT_EQ(infos.size(), 2u); // the collision grid and the picture
    const khy::ScriptTwoD::MapInfo* grid = nullptr;
    const khy::ScriptTwoD::MapInfo* view = nullptr;
    for (const auto& m : infos) (t.projectMapName(m.id).empty() ? view : grid) = &m;
    ASSERT_NE(grid, nullptr);
    ASSERT_NE(view, nullptr);
    EXPECT_TRUE(grid->collides);   // walls stop bodies on the grid
    EXPECT_FALSE(grid->visible);   // ...which is not drawn
    EXPECT_FALSE(view->collides);  // the picture only draws
    EXPECT_TRUE(view->visible);
    EXPECT_EQ(view->width, grid->width);
    // The picture shows every floor cell and the walls right next to a floor; rock deep inside stays empty.
    const khy::Tilemap* g = t.editableMap(grid->id);
    const khy::Tilemap* v = t.editableMap(view->id);
    ASSERT_NE(g, nullptr);
    ASSERT_NE(v, nullptr);
    int floors = 0, rim = 0, empty = 0;
    for (int y = 0; y < g->height(); ++y)
        for (int x = 0; x < g->width(); ++x) {
            const int gt = g->at(x, y), vt = v->at(x, y);
            if (!g->solid(uint16_t(gt))) {
                ASSERT_EQ(vt, gt); // floor: drawn
                ++floors;
            } else if (vt == gt) {
                ++rim; // a wall with a floor beside it
            } else {
                ASSERT_EQ(vt, 0);
                ++empty;
            }
        }
    EXPECT_GT(floors, 0);
    EXPECT_GT(rim, 0);
    EXPECT_GT(empty, 0); // not every rock cell is drawn
    // Painting a floor tile on the grid reaches the picture on the next update.
    khy::Tilemap* gm = t.editableMap(grid->id);
    gm->set(1, 1, 3);
    t.update(0.0f);
    EXPECT_EQ(t.editableMap(view->id)->at(1, 1), 3);
}

TEST(TwoDDungeon, IsometricPointsGoThereAndBack) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto d = settings();
    d.view = "isometric";
    ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
    for (const glm::vec2 plan : { glm::vec2(26.5f, 3.5f), glm::vec2(0.5f, 0.5f), glm::vec2(10.25f, 20.75f) }) {
        glm::vec2 screen, back;
        ASSERT_TRUE(t.isoScreen("dungeon", plan, screen));
        ASSERT_TRUE(t.isoPlan("dungeon", screen, back));
        EXPECT_NEAR(back.x, plan.x, 1e-3f);
        EXPECT_NEAR(back.y, plan.y, 1e-3f);
    }
    // Moving along +x on the grid goes right and down on screen; along +y right and up.
    glm::vec2 a, b, c;
    ASSERT_TRUE(t.isoScreen("dungeon", glm::vec2(5.5f, 5.5f), a));
    ASSERT_TRUE(t.isoScreen("dungeon", glm::vec2(6.5f, 5.5f), b));
    ASSERT_TRUE(t.isoScreen("dungeon", glm::vec2(5.5f, 6.5f), c));
    EXPECT_GT(b.x, a.x);
    EXPECT_LT(b.y, a.y);
    EXPECT_GT(c.x, a.x);
    EXPECT_GT(c.y, a.y);
    // A top-down dungeon has no isometric picture.
    khy::ScriptTwoD u(nullptr);
    p.attach(u);
    ASSERT_TRUE(u.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto e = settings();
    ASSERT_TRUE(u.makeProjectDungeon(e, &err)) << err;
    glm::vec2 none;
    EXPECT_FALSE(u.isoScreen("dungeon", glm::vec2(1.0f), none));
}

TEST(TwoDDungeon, IsometricComesBackAfterSaveAndLoadAndGoesWithUndo) {
    Project p;
    std::string err;
    {
        khy::ScriptTwoD t(nullptr);
        p.attach(t);
        ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
        const auto before = t.snapshotProjectDungeon("dungeon");
        auto d = settings();
        d.view = "isometric";
        ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
        ASSERT_TRUE(t.saveProject(nullptr, &err)) << err;
        t.restoreProjectDungeon("dungeon", before);
        EXPECT_TRUE(t.mapInfos().empty()); // the picture went with the grid
    }
    khy::ScriptTwoD again(nullptr);
    p.attach(again);
    ASSERT_TRUE(again.loadProject(&err)) << err;
    EXPECT_EQ(again.mapInfos().size(), 2u);
    glm::vec2 s;
    EXPECT_TRUE(again.isoScreen("dungeon", glm::vec2(3.5f, 3.5f), s));
}

TEST(TwoDDungeon, MakingItTopDownAgainDropsThePicture) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto d = settings();
    d.view = "isometric";
    ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
    ASSERT_EQ(t.mapInfos().size(), 2u);
    d.view = "top-down";
    ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
    ASSERT_EQ(t.mapInfos().size(), 1u);
    EXPECT_TRUE(t.mapInfos()[0].visible);
}

TEST(TwoDDungeon, TheCameraFitsTheWholeDungeonUnlessAScriptChoseOne) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto d = settings();
    ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
    EXPECT_NEAR(t.cameraCentre().x, float(d.width) * 0.5f, 1e-3f);
    EXPECT_NEAR(t.cameraCentre().y, float(d.height) * 0.5f, 1e-3f);
    EXPECT_GE(t.cameraHeight(), float(d.height));
    EXPECT_LE(t.cameraHeight(), float(d.height) * 1.2f);
}

TEST(TwoDDungeon, TheEditorsSceneViewIsWhereTheCameraLooks) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto d = settings();
    ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
    const glm::vec2 look = t.cameraCentre();
    const float aspect = 16.0f / 9.0f;
    // Whole window: the camera looks at the middle of the picture.
    glm::vec4 clip = t.viewProj(aspect) * glm::vec4(look, 0.0f, 1.0f);
    EXPECT_NEAR(clip.x, 0.0f, 1e-4f);
    EXPECT_NEAR(clip.y, 0.0f, 1e-4f);
    // The scene view is a part of the window (the editor's panels take the rest): what the camera looks at is in the middle of that part.
    t.setViewRect({ 0.25f, 0.10f, 0.50f, 0.40f }); // x 25..75 %, y 10..50 % from the top
    clip = t.viewProj(aspect) * glm::vec4(look, 0.0f, 1.0f);
    EXPECT_NEAR(clip.x, 0.0f, 1e-4f);                // the part's middle is x = 50 %
    EXPECT_NEAR(clip.y, -(1.0f - 0.3f * 2.0f), 1e-4f); // y = 30 % from the top; clip y is flipped (down is +)
    // The part's height shows the camera's view height: a point half a view height above the look point is at the part's top edge.
    clip = t.viewProj(aspect) * glm::vec4(look + glm::vec2(0.0f, t.cameraHeight() * 0.5f), 0.0f, 1.0f);
    EXPECT_NEAR(clip.y, -(1.0f - 0.1f * 2.0f), 1e-3f);
}

TEST(TwoDDungeon, TheSideViewLooksAtTheFirstChamberAndTheAirIsEmpty) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto d = settings();
    d.view = "side-scroller";
    ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
    const auto& first = d.roomList.front();
    EXPECT_NEAR(t.cameraCentre().x, float(first.x) + float(first.w) * 0.5f, 1e-3f);
    EXPECT_NEAR(t.cameraHeight(), float(first.h + 4), 1e-3f); // about one chamber's height: tiles big enough to read
    const khy::Tilemap* map = t.editableMap(t.mapInfos()[0].id);
    EXPECT_EQ(map->at(d.start.x, d.start.y), 0); // the air is empty, not a floor tile
    EXPECT_EQ(map->at(d.start.x, d.start.y - 1), 9); // the rock under it is the wall tile
}

TEST(TwoDDungeon, WallsAndFloorDifferInColourAndInBrightness) {
    Project p;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
    auto lum = [](const glm::vec4& c) { return 0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b; };
    for (const char* view : { "top-down", "isometric", "side-scroller" }) {
        khy::ScriptTwoD u(nullptr);
        p.attach(u);
        ASSERT_TRUE(u.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
        auto d = settings();
        d.view = view;
        ASSERT_TRUE(u.makeProjectDungeon(d, &err)) << err;
        std::vector<khy::ScriptTwoD::Quad> quads;
        u.buildQuads(16.0f / 9.0f, quads);
        std::vector<glm::vec4> colours; // the colours of the drawn tiles (not the paper)
        for (const auto& q : quads)
            if (q.atlas >= 0 && std::find(colours.begin(), colours.end(), q.color) == colours.end()) colours.push_back(q.color);
        if (std::string(view) == "side-scroller") {
            // The air is empty: only walls are drawn, dark on the paper (0.94, 0.93, 0.9).
            ASSERT_EQ(colours.size(), 1u);
            EXPECT_GT(lum(glm::vec4(0.94f, 0.93f, 0.9f, 1.0f)) - lum(colours[0]), 0.4f);
            continue;
        }
        ASSERT_EQ(colours.size(), 2u) << view; // floor and wall
        EXPECT_GT(std::abs(lum(colours[0]) - lum(colours[1])), 0.4f) << view; // brightness differs a lot: walls and floor read in greyscale too
        EXPECT_GT(glm::length(glm::vec3(colours[0]) - glm::vec3(colours[1])), 0.5f) << view; // and colour
    }
}

TEST(TwoDDungeon, TheColoursAreKeptWithTheDungeon) {
    Project p;
    std::string err;
    {
        khy::ScriptTwoD t(nullptr);
        p.attach(t);
        ASSERT_TRUE(t.addProjectAtlas("a", "assets/tiles.bmp", 32, &err));
        auto d = settings();
        d.floorColour = { 0.9f, 0.8f, 0.5f };
        d.wallColour = { 0.1f, 0.2f, 0.3f };
        ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
        ASSERT_TRUE(t.saveProject(nullptr, &err)) << err;
    }
    khy::ScriptTwoD again(nullptr);
    p.attach(again);
    ASSERT_TRUE(again.loadProject(&err)) << err;
    ASSERT_EQ(again.projectDungeons().size(), 1u);
    EXPECT_NEAR(again.projectDungeons()[0].wallColour.z, 0.3f, 1e-4f);
    std::vector<khy::ScriptTwoD::Quad> quads;
    again.buildQuads(16.0f / 9.0f, quads);
    bool sawWall = false;
    for (const auto& q : quads)
        if (q.atlas >= 0 && std::abs(q.color.b - 0.3f) < 1e-4f && std::abs(q.color.r - 0.1f) < 1e-4f) sawWall = true;
    EXPECT_TRUE(sawWall);
}

// ---- Clean drawing of hand-drawn art: proportions, filtering, whole-pixel zoom, no bleeding between cells

TEST(TwoDDrawing, ASpriteWithOneSizeZeroKeepsThePicturesProportions) {
    Project p;
    Project::writeBmp(p.root / "scripts" / "tall.bmp", 64, 128); // a spear: twice as tall as wide
    khy::ScriptVM vm;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    t.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        assert(twod.atlas("tall", "tall.bmp", 1, 1))
        twod.sprite{atlas = "tall", pos = Vec(0, 0), size = Vec(0, 1.8)}
        twod.sprite{atlas = "tall", pos = Vec(5, 0), size = Vec(0.5, 0)}
        twod.sprite{atlas = "tall", pos = Vec(9, 0), size = Vec(0, 0)}   -- both 0: one tile high
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    std::vector<khy::ScriptTwoD::Quad> quads;
    t.buildQuads(16.0f / 9.0f, quads);
    std::vector<glm::vec2> sizes; // each sprite's width and height as drawn
    for (const auto& q : quads)
        if (q.atlas >= 0) sizes.push_back({ q.corners[1].x - q.corners[0].x, q.corners[3].y - q.corners[0].y });
    ASSERT_EQ(sizes.size(), 3u);
    for (const glm::vec2& z : sizes) EXPECT_NEAR(z.y / z.x, 2.0f, 1e-3f) << z.x << " x " << z.y; // always twice as tall as wide
    EXPECT_NEAR(sizes[0].y, 1.8f, 1e-3f);
    EXPECT_NEAR(sizes[1].x, 0.5f, 1e-3f);
}

TEST(TwoDDrawing, SmoothCellsStayHalfATexelInsideAndPixelCellsDoNot) {
    Project p;
    khy::ScriptTwoD smooth(nullptr), pixel(nullptr);
    p.attach(smooth);
    p.attach(pixel);
    std::string err;
    ASSERT_TRUE(smooth.addProjectAtlas("a", "assets/tiles.bmp", 32, &err, true)) << err;
    ASSERT_TRUE(pixel.addProjectAtlas("a", "assets/tiles.bmp", 32, &err, false)) << err;
    for (khy::ScriptTwoD* t : { &smooth, &pixel }) {
        const int id = t->addProjectMap("m", "a", 1, 1, 1.0f, &err);
        ASSERT_GE(id, 0) << err;
        t->editableMap(id)->set(0, 0, 2); // the second cell of the 128 x 64 sheet: x from 32 to 64 px, y from 0 to 32
    }
    auto uvOf = [](khy::ScriptTwoD& t) {
        std::vector<khy::ScriptTwoD::Quad> quads;
        t.buildQuads(1.0f, quads);
        for (const auto& q : quads)
            if (q.atlas >= 0) return q.uv;
        return glm::vec4(-1.0f);
    };
    const glm::vec4 px = uvOf(pixel), sm = uvOf(smooth);
    EXPECT_NEAR(px.x, 32.0f / 128.0f, 1e-6f);
    EXPECT_NEAR(px.z, 64.0f / 128.0f, 1e-6f);
    EXPECT_NEAR(px.y, 0.0f, 1e-6f);
    EXPECT_NEAR(px.w, 32.0f / 64.0f, 1e-6f);
    EXPECT_NEAR(sm.x, 32.0f / 128.0f + 0.5f / 128.0f, 1e-6f); // half a texel in on every side
    EXPECT_NEAR(sm.z, 64.0f / 128.0f - 0.5f / 128.0f, 1e-6f);
    EXPECT_NEAR(sm.y, 0.5f / 64.0f, 1e-6f);
    EXPECT_NEAR(sm.w, 32.0f / 64.0f - 0.5f / 64.0f, 1e-6f);
}

TEST(TwoDDrawing, PixelsPerUnitMakesTheZoomWholeAndTheCameraLandOnWholePixels) {
    Project p;
    khy::ScriptVM vm;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    t.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        twod.camera(10.003, 4.0, 10)         -- not on a whole pixel
        assert(twod.pixelsPerUnit() == 0)
        assert(twod.pixelsPerUnit(64) == 64)
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    EXPECT_FLOAT_EQ(t.pixelsPerUnit(), 64.0f);
    t.setFramePixels(720.0f); // a 720 pixel high frame at 64 pixels a unit shows 11.25 units
    const float aspect = 16.0f / 9.0f;
    // The camera is on whole pixels: 10.003 * 64 = 640.19 -> 640 -> x = 10.0 exactly.
    glm::vec4 clip = t.viewProj(aspect) * glm::vec4(10.0f, 4.0f, 0.0f, 1.0f);
    EXPECT_NEAR(clip.x, 0.0f, 1e-6f);
    // One unit up is 64 of the 720 pixels: 64 / 360 of the half height (clip y points down).
    clip = t.viewProj(aspect) * glm::vec4(10.0f, 5.0f, 0.0f, 1.0f);
    EXPECT_NEAR(clip.y, -64.0f / 360.0f, 1e-5f);
    // A bigger or smaller frame keeps 64 pixels a unit.
    t.setFramePixels(1080.0f);
    clip = t.viewProj(aspect) * glm::vec4(10.0f, 5.0f, 0.0f, 1.0f);
    EXPECT_NEAR(clip.y, -64.0f / 540.0f, 1e-5f);
}

TEST(TwoDDrawing, TheFilterAndThePixelsPerUnitAreKeptInTheProject) {
    Project p;
    std::string err;
    {
        khy::ScriptTwoD t(nullptr);
        p.attach(t);
        ASSERT_TRUE(t.addProjectAtlas("soft", "assets/tiles.bmp", 32, &err, true)) << err;
        ASSERT_TRUE(t.addProjectAtlas("crisp", "assets/tiles.bmp", 32, &err, false)) << err;
        t.setPixelsPerUnit(48.0f);
        ASSERT_TRUE(t.saveProject(nullptr, &err)) << err;
    }
    khy::ScriptTwoD again(nullptr);
    p.attach(again);
    ASSERT_TRUE(again.loadProject(&err)) << err;
    ASSERT_EQ(again.projectAtlases().size(), 2u);
    EXPECT_TRUE(again.projectAtlases()[0].smooth);
    EXPECT_FALSE(again.projectAtlases()[1].smooth);
    EXPECT_FLOAT_EQ(again.pixelsPerUnit(), 48.0f);
}

// ---- A script sees the project's tilemaps, tile pictures and assets at once

TEST(TwoDProjectScripts, TheDungeonAndTheTilePictureAreThereWhenTheScriptStarts) {
    Project p;
    std::string err;
    {
        khy::ScriptTwoD t(nullptr);
        p.attach(t);
        ASSERT_TRUE(t.addProjectAtlas("tiles", "assets/tiles.bmp", 32, &err)) << err;
        auto d = settings();
        ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
        ASSERT_TRUE(t.saveProject(nullptr, &err)) << err;
    }
    khy::ScriptVM vm;
    khy::ScriptTwoD again(nullptr);
    p.attach(again);
    again.bind(vm); // no update has run: the project must already be loaded
    ASSERT_TRUE(vm.runString(R"(
        local d = assert(twod.dungeon("dungeon"))
        assert(d.floorTile == 3 and d.wallTile == 9, d.floorTile)
        assert(#d.enemies > 0 and #d.coins == 5)
        twod.sprite{atlas = "tiles", frame = 1, pos = d.start}   -- the tile picture of the project, named at once
        assert(twod.atlas("pic", "tiles.bmp", 4, 2))             -- found in the project's assets/ folder
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
}

// G69: a picture brought in with Import lands in assets/textures/ (AssetImport): a script names it with no folder in front.
TEST(TwoDProject, AnImportedPictureIsFoundByItsNameAlone) {
    Project p;
    fs::create_directories(p.root / "assets" / "textures");
    Project::writeBmp(p.root / "assets" / "textures" / "hero.bmp", 16, 16);
    khy::ScriptVM vm;
    khy::ScriptTwoD t(nullptr);
    p.attach(t);
    t.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        assert(twod.atlas("hero", "hero.bmp", 1, 1))
        local ok, why = twod.atlas("ghost", "ghost.bmp", 1, 1)
        assert(ok == nil and why:find("assets/textures/", 1, true), why)
    )", "game.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
}

// A helper, not a test: with KHY_WRITE_FIXTURE_DIR set it writes a project (a tile picture and a dungeon of KHY_FIXTURE_VIEW) so the kit scripts can be
// run headless on a real dungeon (tools/check_game with KHY_PROJECT_DIR). Skipped otherwise.
TEST(TwoDFixtures, WriteAProjectForThePictures) {
    const char* dir = std::getenv("KHY_WRITE_FIXTURE_DIR");
    if (!dir || !*dir) GTEST_SKIP() << "KHY_WRITE_FIXTURE_DIR is not set";
    const char* view = std::getenv("KHY_FIXTURE_VIEW");
    const char* image = std::getenv("KHY_FIXTURE_IMAGE");
    const char* floorTile = std::getenv("KHY_FIXTURE_FLOOR");
    const char* wallTile = std::getenv("KHY_FIXTURE_WALL");
    khy::ScriptTwoD t(nullptr);
    t.searchDirs = { fs::path(dir) / "scripts" };
    std::string err;
    ASSERT_TRUE(t.addProjectAtlas("tiles", image ? image : "assets/kenney/tilesheet.png", 64, &err)) << err;
    khy::ScriptTwoD::ProjectDungeon d;
    d.view = view ? view : "top-down";
    d.floorTile = floorTile ? khy::toInt(floorTile) : 1;
    d.wallTile = wallTile ? khy::toInt(wallTile) : 7;
    ASSERT_TRUE(t.makeProjectDungeon(d, &err)) << err;
    ASSERT_TRUE(t.saveProject(nullptr, &err)) << err;
}

// G78: the 2D tab's picture list is read again when the editor writes files into the project (an import, a dropped file:
// m_projectFilesSerial goes up) and when the list is opened (a file copied in by hand), never only once.
TEST(TwoDProject, APictureImportedLaterIsInThePictureList) {
    Project p;
    khy::EditorModule::ProjectPictures pics;
    EXPECT_TRUE(pics.refresh(p.root, 0));
    ASSERT_EQ(pics.files, (std::vector<std::string>{ "assets/tiles.bmp", "assets/tiny.bmp" }));
    pics.pick = 1; // tiny.bmp
    // Nothing changed: the folder is not read again.
    EXPECT_FALSE(pics.refresh(p.root, 0));
    // An import (or a drop) writes a picture and counts up the serial: it is in the list, and the picked one stays picked.
    fs::create_directories(p.root / "assets" / "textures");
    Project::writeBmp(p.root / "assets" / "textures" / "hero.bmp", 16, 16);
    EXPECT_TRUE(pics.refresh(p.root, 1));
    EXPECT_NE(std::find(pics.files.begin(), pics.files.end(), "assets/textures/hero.bmp"), pics.files.end());
    ASSERT_GE(pics.pick, 0);
    EXPECT_EQ(pics.files[size_t(pics.pick)], "assets/tiny.bmp");
    // A file copied in by hand: the same serial, but opening the list reads the folder again.
    Project::writeBmp(p.root / "assets" / "walls.bmp", 16, 16);
    EXPECT_FALSE(pics.refresh(p.root, 1));
    EXPECT_EQ(std::find(pics.files.begin(), pics.files.end(), "assets/walls.bmp"), pics.files.end());
    EXPECT_TRUE(pics.refresh(p.root, 1, true));
    EXPECT_NE(std::find(pics.files.begin(), pics.files.end(), "assets/walls.bmp"), pics.files.end());
}
