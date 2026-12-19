// Baked scenes (.kkb, docs/BAKING_DATA.md): the same scene as the text file,
// used only while that text is unchanged, and never trusted unverified.

#include "khy/Hash.h"
#include "khy/SceneFile.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>
#include <utility>

using namespace khy;
namespace fs = std::filesystem;

namespace {

std::string readAll(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
void writeAll(const fs::path& p, const std::string& s) { std::ofstream(p, std::ios::binary) << s; }

fs::path freshDir(const std::string& name) {
    const fs::path d = fs::path(::testing::TempDir()) / ("khy_bake_" + name);
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}

// Everything the format has, so a field the baker forgets shows up.
SceneFile everything() {
    SceneFile s;
    s.name = "Everything";
    s.description = "Every field, \"quoted\", and ünïcode";
    s.packs = {"PolygonTown_Source_Files", "PolygonFarm"};
    s.spawn = {1.5f, 0.05f, -3.25f};
    s.spawnYaw = 135.0f;
    s.groundSize = {60.0f, 40.0f};
    s.groundColor = {0.3f, 0.4f, 0.2f};
    s.worldSeed = 4242;
    s.mood = "golden_hour";
    s.hasSun = true;
    s.sunDirection = glm::normalize(glm::vec3(-0.4f, -1.0f, -0.3f));
    s.sunColor = {1.0f, 0.9f, 0.8f};
    s.sunIntensity = 1.25f;
    s.hasAmbient = true;
    s.ambient = {0.2f, 0.21f, 0.22f};
    s.lights.push_back({{3.0f, 2.5f, 0.0f}, {1.0f, 0.7f, 0.4f}, 2.0f});
    s.graph.name = "Level";
    s.graph.add("event:Start", {0.0f, 0.0f});
    NodeGraph bat;
    bat.name = "Bat";
    bat.add("event:Hit", {10.0f, 20.0f});
    s.recipes["bat"] = bat;
    SceneObject a;
    a.asset = "SM_Bld_House_Preset_03";
    a.position = {-15.0f, 0.0f, -13.0f};
    a.yaw = 90.0f;
    a.collision = SceneObject::Collision::Box;
    a.pitch = 12.0f; // a leant sign (format 4)
    a.roll = -8.0f;
    // The editor's own fields (G899: format 1 left them out, so a shipped game lost its road colours and hidden walls).
    a.script = "bell.lua";
    a.label = "Big house";
    a.group = "Town1/Street";
    a.tint = {0.62f, 0.62f, 0.64f};
    a.hidden = true;
    // Its own look (format 3): models.color's colours by material number, and its paint.
    a.colours = { { 0, { 0.9f, 0.1f, 0.1f } }, { 3, { 0.2f, 0.3f, 0.4f } } };
    a.paint.main = glm::vec3(0.1f, 0.5f, 0.9f);
    a.paint.decal = "assets/decals/logo.png";
    s.objects.push_back(a);
    SceneObject b;
    b.asset = "SM_Env_Grass_01";
    b.position = {-22.5f, 0.0f, 7.5f};
    b.scale = {2.0f, 1.5f, 2.0f};
    b.collision = SceneObject::Collision::None;
    b.pivot = true;
    b.gridCount = {10, 4};
    b.gridStep = {5.0f, 5.0f};
    b.pack = "PolygonFarm";
    b.texture = "PolygonFarm_Texture_02.png";
    b.breakable = "wood";
    b.fractureSeed = 77;
    b.graph = std::move(bat);
    s.objects.push_back(b);
    s.objects.push_back(a); // the same asset twice: stored once
    return s;
}

SceneFile roundTrip(const SceneFile& s, uint64_t hash = 0) {
    const std::string bytes = s.bake(hash);
    SceneFile back;
    std::string why;
    uint64_t bakedHash = 0;
    EXPECT_TRUE(SceneFile::fromBaked(bytes.data(), bytes.size(), back, &why, &bakedHash)) << why;
    EXPECT_EQ(bakedHash, hash);
    return back;
}

} // namespace

TEST(SceneBake, EveryFieldSurvives) {
    const SceneFile s = everything();
    EXPECT_EQ(roundTrip(s, 0x1234).toJson(), s.toJson());
}

TEST(SceneBake, TheRealScenesSurvive) {
    const fs::path root = KHY_SOURCE_DIR;
    int checked = 0;
    for (const fs::path& p : {root / "assets/scenes/town_block.scene.json", root / "assets/scenes/farm.scene.json", root / "assets/scenes/forest_trail.scene.json",
                              root / "games/showcase/course_art.scene.json"}) {
        const SceneFile s = SceneFile::load(p.string());
        EXPECT_EQ(roundTrip(s).toJson(), s.toJson()) << p;
        ++checked;
    }
    EXPECT_EQ(checked, 4);
}

TEST(SceneBake, BakedPathSitsBesideTheText) {
    EXPECT_EQ(SceneFile::bakedPath("scenes/forest.scene.json"), "scenes/forest.scene.kkb");
    EXPECT_EQ(SceneFile::bakedPath("scenes/forest.scene.yml"), "scenes/forest.scene.kkb");
    EXPECT_EQ(SceneFile::bakedPath("scenes/forest.scene.YAML"), "scenes/forest.scene.kkb");
    EXPECT_EQ(SceneFile::bakedPath("scenes/forest.scene.kkb"), "scenes/forest.scene.kkb");
    EXPECT_EQ(SceneFile::bakedPath("my.levels/forest"), "my.levels/forest.kkb");
}

TEST(SceneBake, LoadTakesAFreshBakeAndIgnoresAStaleOne) {
    const fs::path dir = freshDir("fresh");
    const fs::path text = dir / "level.scene.json";
    SceneFile s = everything();
    writeAll(text, s.toJson());
    const std::string original = readAll(text);
    writeAll(dir / "level.scene.kkb", s.bake(hash64(original)));

    SceneFile::LoadInfo info;
    EXPECT_EQ(SceneFile::load(text.string(), &info).toJson(), s.toJson());
    EXPECT_TRUE(info.baked);
    EXPECT_EQ(fs::path(info.file).filename(), "level.scene.kkb");

    // The author edits the text: the .kkb no longer matches and is ignored.
    s.name = "Edited by hand";
    writeAll(text, s.toJson());
    const SceneFile edited = SceneFile::load(text.string(), &info);
    EXPECT_EQ(edited.name, "Edited by hand");
    EXPECT_FALSE(info.baked);
    EXPECT_NE(info.note.find("older than its text"), std::string::npos) << info.note;
}

TEST(SceneBake, YamlSpellingUsesTheSameBake) {
    const fs::path dir = freshDir("yaml");
    const fs::path yml = dir / "level.scene.yml";
    writeAll(yml, "format: khy.scene\nversion: 1\nname: From YAML\nobjects:\n  - asset: SM_Prop_Box_01\n    position: [1, 0, 2]\n");
    const SceneFile s = SceneFile::load(yml.string());
    writeAll(dir / "level.scene.kkb", s.bake(hash64(readAll(yml))));
    SceneFile::LoadInfo info;
    // Asked for the .json name, as games do: the .yml is the text, its bake is used.
    EXPECT_EQ(SceneFile::load((dir / "level.scene.json").string(), &info).name, "From YAML");
    EXPECT_TRUE(info.baked);
}

TEST(SceneBake, ABakeWithoutItsTextIsReadOnItsOwn) {
    // A shipped game may carry only the .kkb.
    const fs::path dir = freshDir("alone");
    writeAll(dir / "level.scene.kkb", everything().bake(42));
    SceneFile::LoadInfo info;
    EXPECT_EQ(SceneFile::load((dir / "level.scene.json").string(), &info).name, "Everything");
    EXPECT_TRUE(info.baked);
}

TEST(SceneBake, ADamagedBakeFallsBackToTheText) {
    const fs::path dir = freshDir("damaged");
    const fs::path text = dir / "level.scene.json";
    const SceneFile s = everything();
    writeAll(text, s.toJson());
    std::string bytes = s.bake(hash64(readAll(text)));
    bytes.resize(bytes.size() / 2);
    writeAll(dir / "level.scene.kkb", bytes);
    SceneFile::LoadInfo info;
    EXPECT_EQ(SceneFile::load(text.string(), &info).toJson(), s.toJson());
    EXPECT_FALSE(info.baked);
    EXPECT_FALSE(info.note.empty());
    // No text to fall back to: an error naming the file, not a crash.
    fs::remove(text);
    EXPECT_THROW(SceneFile::load(text.string()), std::runtime_error);
}

TEST(SceneBake, DamagedBytesAreRefusedNeverReadOutOfBounds) {
    // Every truncation and a spread of flipped bytes: each one is either
    // refused or reads as a valid scene. Under ASan/UBSan this also proves
    // nothing is read past the buffer.
    const std::string good = everything().bake(7);
    const std::string goodJson = everything().toJson();
    SceneFile out;
    for (size_t n = 0; n < good.size(); ++n) {
        // Cutting only trailing padding leaves a whole scene; anything else is refused.
        const std::string cut = good.substr(0, n);
        if (SceneFile::fromBaked(cut.data(), cut.size(), out)) {
            EXPECT_EQ(out.toJson(), goodJson) << "a file cut to " << n << " bytes read wrong";
        }
    }
    size_t accepted = 0;
    for (size_t i = 0; i < good.size(); ++i) {
        for (uint8_t flip : std::initializer_list<uint8_t>{ 0x01, 0x80, 0xff }) {
            std::string bad = good;
            bad[i] = static_cast<char>(static_cast<uint8_t>(bad[i]) ^ flip);
            if (SceneFile::fromBaked(bad.data(), bad.size(), out)) ++accepted; // e.g. a changed float: still a scene
        }
    }
    SUCCEED() << accepted << " of " << good.size() * 3 << " flipped files still read as a scene";
    EXPECT_FALSE(SceneFile::fromBaked(nullptr, 0, out));
    const std::string json = everything().toJson();
    std::string why;
    EXPECT_FALSE(SceneFile::fromBaked(json.data(), json.size(), out, &why));
    EXPECT_NE(why.find("not a baked scene"), std::string::npos);
}

TEST(SceneBake, TheTextLoadersLimitsHoldForBakesToo) {
    SceneFile s = everything();
    s.objects.at(1).gridCount = {200, 200}; // 40,000 cells: the text loader refuses this
    const std::string bytes = s.bake();
    SceneFile out;
    std::string why;
    EXPECT_FALSE(SceneFile::fromBaked(bytes.data(), bytes.size(), out, &why));
    EXPECT_NE(why.find("grid count"), std::string::npos) << why;
    s = everything();
    s.objects.at(0).breakable = "cheese";
    const std::string bytes2 = s.bake();
    EXPECT_FALSE(SceneFile::fromBaked(bytes2.data(), bytes2.size(), out, &why));
}

TEST(SceneBake, AnObjectsOwnColoursAndPaintReadBackAndABadOneIsRefused) {
    const SceneFile s = everything();
    const SceneFile again = SceneFile::parse(s.toJson(), "look.scene.json");
    ASSERT_FALSE(again.objects.empty());
    EXPECT_EQ(again.objects[0].colours, s.objects[0].colours);
    EXPECT_EQ(again.objects[0].paint, s.objects[0].paint);
    EXPECT_TRUE(again.objects[1].colours.empty()); // the grass has none: nothing written for it
    EXPECT_EQ(again.objects[1].lookJson(), "");
    const char* bad = R"({"format": "khy.scene", "version": 1, "objects": [{"asset": "SM_Prop_Crate_01", "colors": {"red": [1, 0, 0]}}]})";
    EXPECT_THROW(SceneFile::parse(bad, "bad.scene.json"), std::runtime_error);
    SceneObject o;
    EXPECT_FALSE(o.lookFromJson("[1, 2]"));
    EXPECT_TRUE(o.lookFromJson(R"({"colors": {"2": [0.5, 0.5, 0.5]}})"));
    ASSERT_EQ(o.colours.count(2), 1u);
    EXPECT_FLOAT_EQ(o.colours[2].x, 0.5f);
}
