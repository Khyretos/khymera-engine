// Project tilemaps (ScriptTwoDProject.cpp): the 2D panel's Tile picture and New tilemap, kept in twod_project.json.

#include "kke/ScriptTwoD.h"

#include <gtest/gtest.h>

#include <cstdint>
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
        root = fs::temp_directory_path() / ("kke_twod_project_" + std::to_string(reinterpret_cast<uintptr_t>(this)));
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
    void attach(kke::ScriptTwoD& t) const { t.searchDirs = { root / "scripts" }; }
};

} // namespace

TEST(TwoDProject, ProjectFolderIsTheParentOfScripts) {
    Project p;
    kke::ScriptTwoD t(nullptr);
    p.attach(t);
    EXPECT_EQ(t.projectFolder(), p.root);
    EXPECT_EQ(t.projectFile(), p.root / "scripts" / "twod_project.json");
}

TEST(TwoDProject, AtlasIsCutIntoTiles) {
    Project p;
    kke::ScriptTwoD t(nullptr);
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
    kke::ScriptTwoD t(nullptr);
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
        kke::ScriptTwoD t(nullptr);
        p.attach(t);
        ASSERT_TRUE(t.addProjectAtlas("dungeon", "assets/tiles.bmp", 32, &err)) << err;
        const int id = t.addProjectMap("level", "dungeon", 5, 4, 2.0f, &err);
        ASSERT_GE(id, 0) << err;
        kke::Tilemap* m = t.editableMap(id);
        ASSERT_NE(m, nullptr);
        m->set(0, 0, 3);
        m->set(4, 3, 7);
        m->setSolid(3, false);
        ASSERT_TRUE(t.saveProject(nullptr, &err)) << err;
    }
    kke::ScriptTwoD again(nullptr);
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
    kke::Tilemap* m = again.editableMap(infos[0].id);
    ASSERT_NE(m, nullptr);
    EXPECT_EQ(m->at(0, 0), 3);
    EXPECT_EQ(m->at(4, 3), 7);
    EXPECT_EQ(m->at(1, 1), 0);
    EXPECT_FALSE(m->solid(3));
    EXPECT_TRUE(m->solid(7));
}

TEST(TwoDProject, UndoTakesAMapAndAnAtlasAway) {
    Project p;
    kke::ScriptTwoD t(nullptr);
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
    kke::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    EXPECT_TRUE(t.loadProject(&err));
    EXPECT_TRUE(t.mapInfos().empty());
}

TEST(TwoDProject, ABadFileIsRefusedWithItsName) {
    Project p;
    std::ofstream(p.root / "scripts" / "twod_project.json") << "{\"format\": \"something-else\"}";
    kke::ScriptTwoD t(nullptr);
    p.attach(t);
    std::string err;
    EXPECT_FALSE(t.loadProject(&err));
    EXPECT_NE(err.find("twod_project.json"), std::string::npos);
}
