// UUIDs for assets and things (task 234, docs/UUIDS.md): the id type, the .meta sidecars, the project's own id,
// editor_placed.json's ids, and the ids in levels and scenes.
#include "TestEnv.h"
#include "khy/AssetIds.h"
#include "khy/EditorEdits.h"
#include "khy/Level.h"
#include "khy/ProjectHistory.h"
#include "khy/ProjectRegistry.h"
#include "khy/RigidWorld.h"
#include "khy/RuntimeFolder.h"
#include "khy/SceneFile.h"
#include "khy/Spline.h"
#include "khy/Uuid.h"
#include "khy/modules/ScriptModule.h"

#include <glm/gtc/quaternion.hpp>
#include <nlohmann/json.hpp>

#include <gtest/gtest.h>

#include <cctype>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <set>

namespace fs = std::filesystem;
using namespace khy;

namespace {

void put(const fs::path& p, const std::string& text = "x") {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

struct TempProject {
    fs::path dir;
    explicit TempProject(const char* name) : dir(khy_test::tempRoot() / (std::string("khy_ids_") + name)) {
        fs::remove_all(dir);
        fs::create_directories(dir);
    }
    ~TempProject() { fs::remove_all(dir); }
};

} // namespace

TEST(Uuid, MakesParsesAndFormats) {
    const Uuid a = Uuid::make();
    const Uuid b = Uuid::make();
    EXPECT_NE(a, b);
    EXPECT_FALSE(a.isNil());
    const std::string text = a.str();
    ASSERT_EQ(text.size(), 36u);
    EXPECT_EQ(text[14], '4') << "version 4: " << text;
    EXPECT_TRUE(text[19] == '8' || text[19] == '9' || text[19] == 'a' || text[19] == 'b') << "RFC 4122 variant: " << text;
    ASSERT_TRUE(Uuid::parse(text));
    EXPECT_EQ(Uuid::parse(text), a);
    std::string upper = text;
    for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
    EXPECT_EQ(Uuid::parse(upper), a) << "either case reads";
    std::set<std::string> seen;
    for (int i = 0; i < 2000; ++i) EXPECT_TRUE(seen.insert(Uuid::make().str()).second);
}

TEST(Uuid, RefusesAnythingElse) {
    EXPECT_FALSE(Uuid::parse(""));
    EXPECT_FALSE(Uuid::parse("not-a-uuid"));
    EXPECT_FALSE(Uuid::parse("00000000-0000-0000-0000-000000000000")) << "nil is no id";
    EXPECT_FALSE(Uuid::parse("3f2b8c1e5d4a4e7b9c3d1a2b3c4d5e6f")) << "no dashes";
    EXPECT_FALSE(Uuid::parse("3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6g")) << "not hex";
    EXPECT_FALSE(Uuid::parse("3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6f0"));
    EXPECT_TRUE(Uuid::looks("3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6f"));
}

TEST(Uuid, DerivedIdsRepeatAndDiffer) {
    const Uuid project = Uuid::make();
    EXPECT_EQ(Uuid::derive(project, "level.lua#3"), Uuid::derive(project, "level.lua#3"));
    EXPECT_NE(Uuid::derive(project, "level.lua#3"), Uuid::derive(project, "level.lua#4"));
    EXPECT_NE(Uuid::derive(project, "level.lua#3"), Uuid::derive(Uuid::make(), "level.lua#3"));
    EXPECT_TRUE(Uuid::looks(Uuid::derive(project, "x").str()));
}

TEST(ProjectRegistry, NothingIsWrittenIntoTheProgramsOwnFiles) {
    const fs::path root = programsRoot();
    if (root.empty() || !fs::is_directory(root)) GTEST_SKIP() << "no build tree or download folder to try with";
    const fs::path shared = root / "khy_test_shared_folder"; // a game folder inside the build tree or download
    std::error_code ec;
    fs::create_directories(shared / "scripts", ec);
    ASSERT_FALSE(ec);
    put(shared / "scripts/a.lua", "print(1)");
    EXPECT_TRUE(project::insideProgramFiles(shared));
    EXPECT_TRUE(project::insideProgramFiles(root));
    std::string why;
    EXPECT_FALSE(project::ensureInfo(shared, &why).has_value());
    EXPECT_FALSE(why.empty());
    EXPECT_FALSE(project::snapshots::keep(shared, "scripts/a.lua", "before save"));
    EXPECT_FALSE(project::logEvent(shared, "placed.saved", {}));
    EXPECT_FALSE(fs::exists(shared / ".khy")) << "no registry, history or snapshot in the program's files";
    TempProject elsewhere("registry_outside");
    EXPECT_FALSE(project::insideProgramFiles(elsewhere.dir));
    EXPECT_TRUE(project::ensureInfo(elsewhere.dir).has_value()) << "a project of its own still gets its registry";
    fs::remove_all(shared, ec);
}

TEST(AssetIds, KindsOfFiles) {
    EXPECT_EQ(assetids::kindOf("assets/models/crate.glb"), "model");
    EXPECT_EQ(assetids::kindOf("assets/Crate.GLB"), "model");
    EXPECT_EQ(assetids::kindOf("assets/sprites/bean.png"), "image");
    EXPECT_EQ(assetids::kindOf("sounds/hit.wav"), "sound");
    EXPECT_EQ(assetids::kindOf("scripts/game.lua"), "script");
    EXPECT_EQ(assetids::kindOf("ui/menu.rml"), "ui");
    EXPECT_EQ(assetids::kindOf("assets/scenes/town.scene.json"), "scene");
    EXPECT_EQ(assetids::kindOf("levels/arena.level.json"), "level");
    EXPECT_EQ(assetids::kindOf("prefabs/torch.prefab.json"), "prefab");
    EXPECT_EQ(assetids::kindOf("animation/walk.json"), "data") << "data files count inside asset folders";
    EXPECT_EQ(assetids::kindOf("game.json"), "") << "configuration is not an asset";
    EXPECT_EQ(assetids::kindOf("scripts/editor_placed.json"), "");
    EXPECT_EQ(assetids::kindOf("assets/crate.glb.meta"), "");
    EXPECT_EQ(assetids::kindOf("src/main.cpp"), "");
    EXPECT_EQ(assetids::kindOf("README.md"), "");
}

TEST(AssetIds, ScanGivesEveryAssetAnIdAndKeepsIt) {
    TempProject p("scan");
    put(p.dir / "assets/crate.glb");
    put(p.dir / "assets/bean.png");
    put(p.dir / "scripts/game.lua");
    put(p.dir / "src/main.cpp");
    put(p.dir / "game.json", "{}");
    put(p.dir / ".git/objects/pack/x.png"); // hidden folders are not entered
    put(p.dir / "build/out.png");

    AssetRegistry first;
    const AssetScanReport r1 = first.scan(p.dir);
    EXPECT_EQ(r1.files, 3);
    EXPECT_EQ(r1.created, 3);
    ASSERT_EQ(first.records().size(), 3u);
    EXPECT_TRUE(fs::exists(p.dir / "assets/crate.glb.meta"));
    EXPECT_FALSE(fs::exists(p.dir / "src/main.cpp.meta"));
    const AssetRecord* crate = first.findPath("assets/crate.glb");
    ASSERT_NE(crate, nullptr);
    EXPECT_EQ(crate->kind, "model");
    EXPECT_EQ(first.find(crate->id)->path, "assets/crate.glb");
    EXPECT_EQ(first.find(crate->id.str())->path, "assets/crate.glb") << "by text too";
    EXPECT_EQ(first.find("nonsense"), nullptr);

    // A second scan changes nothing and finds the same ids.
    AssetRegistry second;
    const AssetScanReport r2 = second.scan(p.dir);
    EXPECT_EQ(r2.created, 0);
    EXPECT_EQ(second.findPath("assets/crate.glb")->id, crate->id);
}

TEST(AssetIds, ReadOnlyScanWritesNothing) {
    TempProject p("readonly");
    put(p.dir / "assets/crate.glb");
    AssetRegistry reg;
    const AssetScanReport r = reg.scan(p.dir, false);
    EXPECT_EQ(r.created, 0);
    EXPECT_TRUE(reg.records().empty());
    EXPECT_FALSE(fs::exists(p.dir / "assets/crate.glb.meta"));
}

TEST(AssetIds, TheIdSurvivesAMoveAndARename) {
    TempProject p("move");
    put(p.dir / "assets/crate.glb");
    AssetRegistry reg;
    reg.scan(p.dir);
    const Uuid id = reg.findPath("assets/crate.glb")->id;

    std::string why;
    ASSERT_TRUE(reg.move("assets/crate.glb", "assets/props/box.glb", &why)) << why;
    EXPECT_FALSE(fs::exists(p.dir / "assets/crate.glb"));
    EXPECT_FALSE(fs::exists(p.dir / "assets/crate.glb.meta"));
    EXPECT_TRUE(fs::exists(p.dir / "assets/props/box.glb.meta"));
    EXPECT_EQ(reg.find(id)->path, "assets/props/box.glb");

    AssetRegistry fresh;
    fresh.scan(p.dir);
    ASSERT_NE(fresh.find(id), nullptr) << "the same id after a new scan";
    EXPECT_EQ(fresh.find(id)->path, "assets/props/box.glb");

    EXPECT_FALSE(reg.move("assets/props/box.glb", "assets/props/box.glb", &why)) << "a file onto itself";
    put(p.dir / "assets/other.glb");
    EXPECT_FALSE(reg.move("assets/props/box.glb", "assets/other.glb", &why)) << "never over another file";
    EXPECT_NE(why.find("already exists"), std::string::npos);
    EXPECT_FALSE(reg.move("assets/props/box.glb", "assets/props/box.txt", &why)) << "not into something that is no asset";
    EXPECT_TRUE(fs::exists(p.dir / "assets/props/box.glb"));
}

TEST(AssetIds, ACopyMadeOutsideTheEngineGetsANewId) {
    TempProject p("copy");
    put(p.dir / "assets/crate.glb");
    AssetRegistry reg;
    reg.scan(p.dir);
    const Uuid id = reg.findPath("assets/crate.glb")->id;
    // The file manager copies both files.
    fs::copy_file(p.dir / "assets/crate.glb", p.dir / "assets/crate_copy.glb");
    fs::copy_file(p.dir / "assets/crate.glb.meta", p.dir / "assets/crate_copy.glb.meta");
    fs::last_write_time(p.dir / "assets/crate_copy.glb", fs::last_write_time(p.dir / "assets/crate.glb") + std::chrono::seconds(10));

    AssetRegistry again;
    const AssetScanReport r = again.scan(p.dir);
    ASSERT_EQ(r.duplicates.size(), 1u);
    EXPECT_EQ(r.duplicates[0].id, id.str());
    EXPECT_EQ(r.duplicates[0].keptBy, "assets/crate.glb") << "the older one is the original";
    ASSERT_EQ(r.duplicates[0].reissued.size(), 1u);
    EXPECT_EQ(r.duplicates[0].reissued[0], "assets/crate_copy.glb");
    EXPECT_EQ(again.findPath("assets/crate.glb")->id, id);
    EXPECT_NE(again.findPath("assets/crate_copy.glb")->id, id);
    // And it is written down: the next scan finds no duplicate.
    AssetRegistry third;
    EXPECT_TRUE(third.scan(p.dir).duplicates.empty());
}

TEST(AssetIds, DamagedAndOrphanSidecars) {
    TempProject p("damaged");
    put(p.dir / "assets/crate.glb");
    put(p.dir / "assets/crate.glb.meta", "{ not json");
    put(p.dir / "assets/gone.png.meta", R"({"format":"khy.meta","version":1,"uuid":"3f2b8c1e-5d4a-4e7b-9c3d-1a2b3c4d5e6f"})");
    AssetRegistry reg;
    const AssetScanReport r = reg.scan(p.dir);
    EXPECT_EQ(r.repaired, 1);
    EXPECT_EQ(r.created, 0);
    ASSERT_EQ(r.orphans.size(), 1u);
    EXPECT_EQ(r.orphans[0], "assets/gone.png.meta");
    bool damaged = true;
    EXPECT_TRUE(assetids::read(p.dir / "assets/crate.glb", &damaged));
    EXPECT_FALSE(damaged);
}

TEST(AssetIds, IdOfMakesOneForANewFileOnly) {
    TempProject p("idof");
    put(p.dir / "assets/a.png");
    AssetRegistry reg;
    reg.scan(p.dir);
    put(p.dir / "assets/b.png");
    const auto b = reg.idOf("assets/b.png");
    if (!b) FAIL() << "nothing there";
    EXPECT_EQ(reg.idOf("assets/b.png"), b) << "the same one again";
    EXPECT_EQ(reg.find(*b)->path, "assets/b.png");
    EXPECT_FALSE(reg.idOf("assets/missing.png"));
    EXPECT_FALSE(reg.idOf("src/main.cpp"));
    EXPECT_FALSE(reg.idOf("assets/c.png", false)) << "no create";
}

TEST(ProjectRegistry, TheProjectKeepsItsOwnId) {
    TempProject p("project");
    EXPECT_TRUE(project::idOf(p.dir, false).isNil());
    EXPECT_FALSE(fs::exists(project::khyDir(p.dir)));
    const auto info = project::ensureInfo(p.dir);
    if (!info) FAIL() << "nothing there";
    EXPECT_FALSE(info->id.isNil());
    EXPECT_EQ(info->engine, "Khymera Engine");
    EXPECT_TRUE(fs::exists(p.dir / ".khy/project.json"));
    EXPECT_TRUE(fs::exists(p.dir / ".khy/.gitignore"));
    EXPECT_EQ(project::idOf(p.dir, false), info->id);
    const auto again = project::ensureInfo(p.dir), read = project::readInfo(p.dir);
    if (!again || !read) FAIL() << "nothing there the second time";
    EXPECT_EQ(again->id, info->id) << "never replaced";
    EXPECT_EQ(read->created, info->created);
    put(p.dir / ".khy/project.json", "garbage");
    EXPECT_FALSE(project::readInfo(p.dir));
}

TEST(ScriptIds, AssetsAndThingsFromAModule) {
    TempProject p("module");
    put(p.dir / "scripts/game.lua", "");
    put(p.dir / "assets/crate.glb");
    ScriptModule scripts((p.dir / "scripts").string());
    EXPECT_EQ(scripts.gameFolder(), p.dir.string());
    const Uuid project = scripts.projectId();
    EXPECT_FALSE(project.isNil());
    EXPECT_EQ(project, scripts.projectId());
    EXPECT_TRUE(fs::exists(p.dir / ".khy/project.json"));
    AssetRegistry& assets = scripts.assetIds();
    ASSERT_NE(assets.findPath("assets/crate.glb"), nullptr);
    EXPECT_NE(assets.findPath("scripts/game.lua"), nullptr) << "scripts are assets too";
    // Nothing placed: no thing has an id, and a made-up one finds nothing.
    EXPECT_EQ(scripts.entityId(7), "");
    EXPECT_EQ(scripts.lightEntityId(0), "");
    EXPECT_EQ(scripts.findEntity(Uuid::make().str()).kind, ScriptModule::EntityRef::Kind::None);
    EXPECT_EQ(scripts.findEntity("nonsense").kind, ScriptModule::EntityRef::Kind::None);
}

TEST(EditorOverridesIds, SavedAndReadBack) {
    TempProject p("placed");
    EditorOverrides o;
    const std::string id = Uuid::make().str();
    o.ids["editor#1"] = id;
    o.added["editor#1"] = "Fox";
    o.models["editor#1"] = {};
    const fs::path file = EditorOverrides::fileIn(p.dir);
    std::string why;
    ASSERT_TRUE(o.save(file, &why)) << why;
    EditorOverrides back;
    ASSERT_TRUE(back.load(file, &why)) << why;
    EXPECT_EQ(back.ids.at("editor#1"), id);
    // A damaged id is refused with the key named.
    put(file, R"({"ids": {"editor#1": "nope"}, "models": {}})");
    EXPECT_FALSE(back.load(file, &why));
    EXPECT_NE(why.find("ids.editor#1"), std::string::npos) << why;
}

TEST(LevelIds, EntitiesAndBrushesKeepTheirIds) {
    Level level;
    LevelBrush floor;
    floor.name = "floor";
    level.brushes.push_back(floor);
    level.brushes.push_back(floor); // two brushes in the same place still get two ids
    LevelEntity start;
    start.classname = "info_player_start";
    level.entities.push_back(start);
    EXPECT_EQ(level.toJson().find("\"id\""), std::string::npos) << "no ids until asked: old files are not changed by loading";
    EXPECT_TRUE(level.ensureIds());
    EXPECT_FALSE(level.ensureIds()) << "the second call changes nothing";
    std::set<std::string> ids = { level.brushes[0].id, level.brushes[1].id, level.entities[0].id };
    EXPECT_EQ(ids.size(), 3u);
    for (const auto& id : ids) EXPECT_TRUE(Uuid::looks(id));

    Level back;
    std::string why;
    ASSERT_TRUE(back.fromJson(level.toJson(), &why)) << why;
    EXPECT_EQ(back.entities[0].id, level.entities[0].id);
    EXPECT_EQ(back.brushes[1].id, level.brushes[1].id);
    ASSERT_NE(back.findEntity(level.entities[0].id), nullptr);
    EXPECT_EQ(back.findEntity(level.entities[0].id)->classname, "info_player_start");
    EXPECT_NE(back.findBrush(level.brushes[0].id), nullptr);
    EXPECT_EQ(back.findEntity(""), nullptr);

    // A copied entry (the same id twice) is told apart.
    back.entities.push_back(back.entities[0]);
    EXPECT_TRUE(back.ensureIds());
    EXPECT_NE(back.entities[0].id, back.entities[1].id);
}

TEST(SceneIds, ObjectsKeepTheirIdsThroughTextAndBakedFiles) {
    SceneFile scene;
    SceneObject a;
    a.asset = "SM_Prop_Crate_01";
    scene.objects.push_back(a);
    scene.objects.push_back(a);
    EXPECT_TRUE(scene.ensureIds());
    EXPECT_FALSE(scene.ensureIds());
    EXPECT_NE(scene.objects[0].id, scene.objects[1].id);

    const SceneFile text = SceneFile::parse(scene.toJson(), "ids");
    EXPECT_EQ(text.objects[0].id, scene.objects[0].id);
    EXPECT_EQ(text.objects[1].id, scene.objects[1].id);

    SceneFile baked;
    std::string error;
    const std::string bytes = scene.bake(0);
    ASSERT_TRUE(SceneFile::fromBaked(bytes.data(), bytes.size(), baked, &error)) << error;
    EXPECT_EQ(baked.objects[1].id, scene.objects[1].id);
    ASSERT_NE(baked.findObject(scene.objects[0].id), nullptr);
    EXPECT_EQ(baked.findObject("nope"), nullptr);
}

// ---- time travel beside git (task 233): files, restore points, and single things inside a JSON file.

// Review R25: the list comes with the project, and Discard in Source Control deletes the file it names.
TEST(ProjectHistory, UnsavedCodeListReachesNothingOutsideTheProject) {
    namespace unsaved = project::unsaved;
    TempProject t("unsaved");
    const fs::path mine = t.dir.parent_path() / "khy_ids_mine.txt"; // someone's own file, beside the project
    std::ofstream(mine) << "mine";
    fs::create_directories(unsaved::folder(t.dir));
    fs::create_directories(t.dir / "scripts");
    std::ofstream(t.dir / "scripts/main.lua") << "saved";
    std::ofstream(unsaved::folder(t.dir) / "1-main.lua") << "not saved";
    const std::string script = (t.dir / "scripts/main.lua").generic_string();
    nlohmann::json list = nlohmann::json::array();
    list.push_back({ { "path", script }, { "file", "../../../khy_ids_mine.txt" }, { "when", "" } });
    list.push_back({ { "path", script }, { "file", mine.generic_string() }, { "when", "" } });
    list.push_back({ { "path", script }, { "file", ".." }, { "when", "" } });
    list.push_back({ { "path", mine.generic_string() }, { "file", "1-main.lua" }, { "when", "" } });
    list.push_back({ { "path", script }, { "file", "1-main.lua" }, { "when", 5 } }); // a wrong type is no reason to throw
    list.push_back({ { "path", 3 }, { "file", "x" } });
    list.push_back("text");
    std::ofstream(unsaved::folder(t.dir) / "unsaved.json") << list.dump();

    const std::vector<unsaved::Kept> kept = unsaved::read(t.dir);
    ASSERT_EQ(kept.size(), 1u);
    EXPECT_EQ(kept[0].path, script);
    EXPECT_EQ(kept[0].file, "1-main.lua");
    EXPECT_TRUE(unsaved::drop(t.dir, kept, 0).empty());
    EXPECT_FALSE(fs::exists(unsaved::folder(t.dir) / "1-main.lua"));
    EXPECT_FALSE(fs::exists(unsaved::folder(t.dir) / "unsaved.json"));
    unsaved::drop(t.dir, { { script, "../../../khy_ids_mine.txt", "" } }, 0); // and drop itself takes no path either
    EXPECT_TRUE(fs::exists(mine));

    // What the editor writes reads back the same.
    ASSERT_TRUE(unsaved::write(t.dir, { { script, "2-main.lua", "2026-12-22 03:00" } }));
    const std::vector<unsaved::Kept> again = unsaved::read(t.dir);
    ASSERT_EQ(again.size(), 1u);
    EXPECT_EQ(again[0].when, "2026-12-22 03:00");
    fs::remove(mine);
}

TEST(ProjectHistory, AFileComesBackAsItWas) {
    TempProject t("hist_file");
    put(t.dir / "scripts/main.lua", "print('one')\n");
    ASSERT_TRUE(project::snapshots::keep(t.dir, "scripts/main.lua", "test"));
    put(t.dir / "scripts/main.lua", "print('two')\n");
    const auto versions = project::snapshots::versions(t.dir, "scripts/main.lua");
    ASSERT_EQ(versions.size(), 1u);
    std::string why;
    ASSERT_TRUE(project::snapshots::restore(t.dir, versions.front(), &why)) << why;
    std::ifstream in(t.dir / "scripts/main.lua");
    std::string text((std::istreambuf_iterator<char>(in)), {});
    EXPECT_EQ(text, "print('one')\n");
    EXPECT_EQ(project::snapshots::versions(t.dir, "scripts/main.lua").size(), 2u) << "the text it had before the restore is kept too";
}

TEST(ProjectHistory, APointPutsBackChangedAndMissingFiles) {
    TempProject t("hist_point");
    put(t.dir / "a.lua", "a1");
    put(t.dir / "b.lua", "b1");
    const std::string id = project::snapshots::takePoint(t.dir, "start");
    ASSERT_FALSE(id.empty());
    put(t.dir / "a.lua", "a2");
    fs::remove(t.dir / "b.lua");
    put(t.dir / "c.lua", "c1");
    project::snapshots::PointDiff d;
    ASSERT_TRUE(project::snapshots::diffPoint(t.dir, id, d));
    EXPECT_EQ(d.changed.size(), 1u);
    EXPECT_EQ(d.missing.size(), 1u);
    EXPECT_EQ(d.added.size(), 1u);
    EXPECT_EQ(project::snapshots::restorePoint(t.dir, id), 2);
    EXPECT_TRUE(fs::exists(t.dir / "b.lua"));
    EXPECT_TRUE(fs::exists(t.dir / "c.lua")) << "files made since stay";
}

TEST(ProjectHistory, AThingKeptInSeveralSectionsComesBackWholeAsOneRow) {
    TempProject t("hist_linked");
    const fs::path file = t.dir / "scripts/editor_placed.json";
    put(file, R"({"added":{"editor#2":"prefab:sphere"},"ids":{"editor#2":"u-2"},"models":{"editor#2":{"pos":[1,0,2]}}})");
    ASSERT_TRUE(project::snapshots::keep(t.dir, "scripts/editor_placed.json", "before save"));
    put(file, R"({"added":{},"ids":{},"models":{}})");
    const auto lost = project::snapshots::lostParts(t.dir, "scripts/editor_placed.json");
    ASSERT_EQ(lost.size(), 1u) << "one thing is one row";
    std::string why;
    ASSERT_TRUE(project::snapshots::restorePart(t.dir, "scripts/editor_placed.json", lost.front().pointer, &why)) << why;
    std::ifstream in(file);
    const nlohmann::json now = nlohmann::json::parse(in);
    EXPECT_EQ(now["added"]["editor#2"], "prefab:sphere");
    EXPECT_EQ(now["ids"]["editor#2"], "u-2");
    EXPECT_EQ(now["models"]["editor#2"]["pos"][2], 2);
}

TEST(ProjectHistory, OneDeletedThingComesBackAndTheRestStays) {
    TempProject t("hist_part");
    const fs::path file = t.dir / "scripts/editor_placed.json";
    put(file, R"({"added":{"Crate_1":{"asset":"crate","pos":[1,0,2]},"Tree_2":{"asset":"tree","pos":[4,0,4]}},"lights":{}})");
    ASSERT_TRUE(project::snapshots::keep(t.dir, "scripts/editor_placed.json", "before save"));
    // the crate is deleted and a new barrel is placed after that
    put(file, R"({"added":{"Tree_2":{"asset":"tree","pos":[9,0,9]},"Barrel_3":{"asset":"barrel","pos":[0,0,0]}},"lights":{}})");
    const auto lost = project::snapshots::lostParts(t.dir, "scripts/editor_placed.json");
    ASSERT_EQ(lost.size(), 1u);
    EXPECT_EQ(lost.front().pointer, "/added/Crate_1");
    std::string why;
    ASSERT_TRUE(project::snapshots::restorePart(t.dir, "scripts/editor_placed.json", "/added/Crate_1", &why)) << why;
    std::ifstream in(file);
    const nlohmann::json now = nlohmann::json::parse(in);
    EXPECT_EQ(now["added"]["Crate_1"]["asset"], "crate");
    EXPECT_EQ(now["added"]["Tree_2"]["pos"][0], 9) << "what was moved since stays where it is now";
    EXPECT_TRUE(now["added"].contains("Barrel_3"));
    EXPECT_TRUE(project::snapshots::lostParts(t.dir, "scripts/editor_placed.json").empty());
    EXPECT_FALSE(project::snapshots::restorePart(t.dir, "scripts/editor_placed.json", "/added/Nothing", &why));
    EXPECT_FALSE(why.empty());
}

TEST(ProjectHistory, AMovedThingIsListedAndPutBackAsItWasWhileTheRestStays) {
    TempProject t("hist_moved");
    const fs::path file = t.dir / "scripts/editor_placed.json";
    put(file, R"({"added":{"editor#2":"prefab:sphere","editor#3":"prefab:cube"},"models":{"editor#2":{"pos":[2.5,0.9,0.5]},"editor#3":{"pos":[0,0,0]}}})");
    ASSERT_TRUE(project::snapshots::keep(t.dir, "scripts/editor_placed.json", "saved"));
    EXPECT_TRUE(project::snapshots::changedParts(t.dir, "scripts/editor_placed.json").empty()) << "nothing moved yet";
    put(file, R"({"added":{"editor#2":"prefab:sphere","editor#3":"prefab:cube"},"models":{"editor#2":{"pos":[-2.5,0.9,0.5]},"editor#3":{"pos":[0,0,0]}}})");
    ASSERT_TRUE(project::snapshots::keep(t.dir, "scripts/editor_placed.json", "saved"));
    const auto moved = project::snapshots::changedParts(t.dir, "scripts/editor_placed.json");
    ASSERT_EQ(moved.size(), 1u);
    EXPECT_EQ(moved.front().pointer, "/models/editor#2");
    EXPECT_TRUE(project::snapshots::lostParts(t.dir, "scripts/editor_placed.json").empty());
    std::string why;
    ASSERT_TRUE(project::snapshots::restorePart(t.dir, "scripts/editor_placed.json", moved.front().pointer, &why, moved.front().time)) << why;
    std::ifstream in(file);
    const nlohmann::json now = nlohmann::json::parse(in);
    EXPECT_EQ(now["models"]["editor#2"]["pos"][0], 2.5);
    EXPECT_EQ(now["models"]["editor#3"]["pos"][0], 0);
    EXPECT_TRUE(project::snapshots::changedParts(t.dir, "scripts/editor_placed.json").size() <= 1u);
}

// ---- the analyzer's isolation rules (R7): a project reads only its own folder.
#include "khy/ProjectHealth.h"
#include "khy/DevTools.h"

namespace {
int count(const project::HealthReport& r, const std::string& code) {
    int n = 0;
    for (const auto& d : r.findings)
        if (d.code == code) ++n;
    return n;
}
} // namespace

TEST(ProjectHealthIsolation, ACleanProjectHasNoOutsideFindings) {
    TempProject t("r7_clean");
    put(t.dir / "game.json", R"({"name":"clean","entry":"scripts/main.lua"})");
    put(t.dir / "assets/hero.png");
    put(t.dir / "scripts/main.lua", "local h = models.load(\"assets/hero.png\")\n");
    put(t.dir / "data/items.json", R"({"icon":"assets/hero.png"})");
    project::HealthOptions o;
    o.writeReport = false;
    const project::HealthReport r = project::analyze(t.dir, o);
    for (const char* c : { "H030", "H031", "H032", "H033" }) EXPECT_EQ(count(r, c), 0) << c;
}

TEST(ProjectHealthIsolation, AnAnimationLibraryIsNotReportedAsUnused) {
    TempProject t("h040_anim");
    put(t.dir / "game.json", R"({"name":"anim"})");
    put(t.dir / "assets/animations/Lib.fbx");
    put(t.dir / "assets/unused.png");
    project::HealthOptions o;
    o.fix = true; // the assets get their ids, so the analyzer knows them
    o.writeReport = false;
    const project::HealthReport r = project::analyze(t.dir, o);
    EXPECT_EQ(count(r, "H040"), 1) << "only the picture nothing uses";
}

TEST(ProjectHealthIsolation, ScriptsAndDataFilesThatReachOutAreFound) {
    TempProject t("r7_out");
    put(t.dir / "game.json", R"({"name":"out"})");
    put(t.dir / "scripts/main.lua", "local a = models.load(\"../../assets/synty/Tree.fbx\")\n");
    put(t.dir / "data/items.json", "{\"icon\": \"/usr/share/pics/a.png\", \"gone\": \"assets/not_here.png\"}\n");
    put(t.dir / "ui/menu.rml", "<img src=\"../shared/logo.png\"/>\n");
    project::HealthOptions o;
    o.writeReport = false;
    const project::HealthReport r = project::analyze(t.dir, o);
    EXPECT_EQ(count(r, "H031"), 3) << "the script, the data file and the UI file each name a place outside";
    EXPECT_EQ(count(r, "H030"), 1) << "a file the project does not have";
}

TEST(ProjectHealthIsolation, ALinkOutOfTheProjectAndAManifestPointingOutAreFound) {
    TempProject t("r7_link");
    TempProject outside("r7_link_outside");
    put(outside.dir / "big.png");
    put(t.dir / "game.json", R"({"name":"link","packs":["../packs/synty"],"title":"A / B"})");
    std::error_code ec;
    fs::create_directory_symlink(outside.dir, t.dir / "assets", ec);
    if (ec) GTEST_SKIP() << "no symbolic links here: " << ec.message();
    project::HealthOptions o;
    o.writeReport = false;
    const project::HealthReport r = project::analyze(t.dir, o);
    EXPECT_EQ(count(r, "H032"), 1);
    EXPECT_EQ(count(r, "H033"), 1) << "packs[0] points out; the title with a slash does not";
}

namespace {
// KHY_PROJECT_DIR for one test (setenv/unsetenv are POSIX; Windows has _putenv_s, "" removes it).
struct ProjectDirEnv {
    explicit ProjectDirEnv(const std::string& value) { set(value); }
    ~ProjectDirEnv() { set(""); }
    static void set(const std::string& value) {
#ifdef _WIN32
        _putenv_s("KHY_PROJECT_DIR", value.c_str());
#else
        if (value.empty()) unsetenv("KHY_PROJECT_DIR");
        else setenv("KHY_PROJECT_DIR", value.c_str(), 1);
#endif
    }
};
} // namespace

// R7 (coordinator 2026-11-25): the Showcase, opened from the launcher, runs its scripts from the build's
// runtime/scripts copy. Ctrl+S said "Saved to scripts/editor_placed.json" but the file and .khy/ landed in runtime/.
// What the editor saves and the project registry belong in the open project's folder.
TEST(ScriptIds, ACompiledGameSavesIntoItsProjectNotTheRuntimeCopy) {
    if (!khy::dev::kEnabled) GTEST_SKIP() << "a shipping build has no developer switches";
    TempProject runtime("runtime_copy");
    TempProject project("open_project");
    put(runtime.dir / "scripts/game.lua", "");
    put(project.dir / "game.json", "{\"title\": \"Showcase\"}");
    put(project.dir / "scripts/game.lua", "");
    ProjectDirEnv env(project.dir.string());
    ScriptModule scripts((runtime.dir / "scripts").string());
    EXPECT_EQ(scripts.gameFolder(), runtime.dir.string()) << "the scripts still run from the copy";
    EXPECT_EQ(scripts.projectFolder(), project.dir.string());
    EXPECT_EQ(scripts.editsDir(), project.dir / "scripts");
    std::string where, why;
    ASSERT_TRUE(scripts.savePlacedOverrides(&where, &why)) << why;
    EXPECT_EQ(fs::path(where), EditorOverrides::fileIn(project.dir / "scripts"));
    EXPECT_FALSE(scripts.projectId().isNil());
    EXPECT_TRUE(fs::exists(project.dir / ".khy/project.json"));
    EXPECT_FALSE(fs::exists(runtime.dir / ".khy")) << "nothing written next to the runtime copy";
    EXPECT_FALSE(fs::exists(runtime.dir / "scripts/editor_placed.json"));
}

TEST(ScriptIds, ALuaProjectKeepsItsOwnScriptsFolder) {
    TempProject p("lua_project");
    put(p.dir / "scripts/game.lua", "");
    ProjectDirEnv env(p.dir.string());
    ScriptModule scripts((p.dir / "scripts").string());
    EXPECT_EQ(scripts.projectFolder(), p.dir.string());
    EXPECT_EQ(scripts.editsDir(), p.dir / "scripts");
}

// The editor's scenes (File > New Scene, Save Scene As): files in the project's scenes/ folder, the open one named in
// editor_placed.json, and names that are files of their own.
TEST(EditorScenes, NewSaveAsAndTheSceneList) {
    TempProject p("scenes_project");
    put(p.dir / "game.json", "{\"title\": \"Scenes\"}");
    put(p.dir / "scripts/game.lua", "");
    ProjectDirEnv env(p.dir.string());
    ScriptModule scripts((p.dir / "scripts").string());
    std::string why, where;
    EXPECT_FALSE(scripts.newScene("../outside", &why)) << "a name is never a path";
    EXPECT_FALSE(scripts.newScene("", &why));
    ASSERT_TRUE(scripts.newScene("level_1", &why)) << why;
    EXPECT_EQ(scripts.openSceneName(), "level_1");
    EXPECT_TRUE(fs::exists(p.dir / "scenes/level_1.scene.json"));
    EXPECT_FALSE(scripts.newScene("level_1", &why)) << "an existing scene is not overwritten";
    ASSERT_TRUE(scripts.saveSceneAs("level-2", &where, &why)) << why;
    EXPECT_EQ(fs::path(where), p.dir / "scenes/level-2.scene.json");
    EXPECT_EQ(scripts.openSceneName(), "level-2");
    EXPECT_EQ(scripts.projectScenes(), (std::vector<std::string>{ "level-2", "level_1" }));
    EditorOverrides saved;
    ASSERT_TRUE(saved.load(EditorOverrides::fileIn(p.dir / "scripts"), &why)) << why;
    EXPECT_EQ(saved.scene, "level-2") << "editor_placed.json remembers the open scene";
    EXPECT_TRUE(saved.added.empty());
    const SceneFile back = SceneFile::load((p.dir / "scenes/level-2.scene.json").string());
    EXPECT_TRUE(back.objects.empty());
}

// Usability check 19 Dec: the things placed with no scene open stay the game's own (editor_placed.json) when a scene
// is opened or saved as, and come back with File > Open Scene > The Game's Own World (closeScene).
TEST(EditorScenes, TheThingsPlacedWithNoSceneOpenAreKeptApart) {
    EditorOverrides placed;
    placed.added["editor#1"] = "prefab:cube";
    placed.added["town1.lua#3"] = "SM_Env_Road_01";
    placed.models["editor#1"].position = glm::vec3(1.0f, 2.0f, 3.0f);
    placed.models["town1.lua#3"].position = glm::vec3(4.0f, 0.0f, 0.0f);
    placed.names["editor#1"] = "Crate";
    placed.locked = { "editor#1", "town1.lua#3" };
    EditorOverrides copy;
    ScriptModule::takeEditorKeyed(placed, copy, false);
    EXPECT_EQ(copy.added.size(), 1u);
    EXPECT_EQ(copy.added.count("editor#1"), 1u);
    EXPECT_EQ(copy.models.at("editor#1").position, glm::vec3(1.0f, 2.0f, 3.0f));
    EXPECT_EQ(copy.names.at("editor#1"), "Crate");
    EXPECT_EQ(copy.locked, (std::set<std::string>{ "editor#1" }));
    EXPECT_EQ(placed.added.size(), 2u) << "a copy leaves the source as it was";
    EditorOverrides moved;
    ScriptModule::takeEditorKeyed(placed, moved, true);
    EXPECT_EQ(placed.added.count("editor#1"), 0u);
    EXPECT_EQ(placed.added.count("town1.lua#3"), 1u) << "a script's thing is not the editor's";
    EXPECT_EQ(placed.models.count("town1.lua#3"), 1u);
    EXPECT_EQ(placed.locked, (std::set<std::string>{ "town1.lua#3" }));
    EXPECT_EQ(moved.added.size(), 1u);
    // Back to the game's own world from a scene, and from none (nothing to do).
    TempProject p("own_world_project");
    put(p.dir / "game.json", "{\"title\": \"Own world\"}");
    put(p.dir / "scripts/game.lua", "");
    ProjectDirEnv env(p.dir.string());
    ScriptModule scripts((p.dir / "scripts").string());
    std::string why;
    EXPECT_TRUE(scripts.closeScene(&why));
    ASSERT_TRUE(scripts.newScene("scratch", &why)) << why;
    EXPECT_EQ(scripts.openSceneName(), "scratch");
    EXPECT_TRUE(scripts.closeScene(&why)) << why;
    EXPECT_TRUE(scripts.openSceneName().empty());
    std::ifstream manifest(p.dir / "game.json");
    const std::string text((std::istreambuf_iterator<char>(manifest)), std::istreambuf_iterator<char>());
    EXPECT_EQ(text.find("startScene"), std::string::npos) << "making or leaving a scene never changes where the game starts";
}

// G899 (Move into Scene): a script model is found again by its script, its file and where the script put it, to the
// centimetre, so a script that spawns more or fewer things before it still finds the same one (its "#N" key would move).
// Scene names are file names (letters, digits, _ and -); a deleted static body is known by where it stood and its size
// to the centimetre; the editor's own models by their "editor#" keys.
TEST(EditorScenes, SceneNamesBodyPlacesAndEditorKeys) {
    EXPECT_TRUE(ScriptModule::validSceneName("town_1"));
    EXPECT_TRUE(ScriptModule::validSceneName("Level-02"));
    EXPECT_FALSE(ScriptModule::validSceneName(""));
    EXPECT_FALSE(ScriptModule::validSceneName("my scene"));
    EXPECT_FALSE(ScriptModule::validSceneName("../town"));
    EXPECT_FALSE(ScriptModule::validSceneName("town.scene"));
    EXPECT_FALSE(ScriptModule::validSceneName(std::string(65, 'a')));
    EXPECT_TRUE(ScriptModule::validSceneName(std::string(64, 'a')));
    const std::string key = ScriptModule::removedBodyKey(glm::vec3(12.344f, 0.5f, -3.0f), glm::vec3(2.0f, 0.25f, 1.0f));
    EXPECT_EQ(key, "1234,50,-300,200,25,100,");
    EXPECT_EQ(ScriptModule::removedBodyKey(glm::vec3(12.341f, 0.502f, -3.001f), glm::vec3(2.0f, 0.25f, 1.0f)), key) << "float noise";
    EXPECT_NE(ScriptModule::removedBodyKey(glm::vec3(12.344f, 0.5f, -3.0f), glm::vec3(2.0f, 0.3f, 1.0f)), key) << "another size";
    TempProject p("scene_names_project");
    put(p.dir / "scripts/game.lua", "");
    ScriptModule scripts((p.dir / "scripts").string());
    EXPECT_TRUE(scripts.isEditorKey("editor#12"));
    EXPECT_FALSE(scripts.isEditorKey("level.lua#3"));
    EXPECT_FALSE(scripts.isEditorKey("my editor#1"));
    EXPECT_EQ(scripts.sceneFileOf("town").filename().string(), "town.scene.json");
    EXPECT_EQ(scripts.sceneFileOf("town").parent_path().filename().string(), "scenes");
    // Before the game starts there is no water to fill a stream with: nothing made, nothing breaks.
    std::vector<NamedSpline> paths(1);
    paths[0].name = "Brook";
    paths[0].spline.look = splineLookPreset("stream");
    for (const float x : { 0.0f, 10.0f }) {
        SplinePoint pt;
        pt.at = glm::vec3(x, 0.0f, 0.0f);
        paths[0].spline.points.push_back(pt);
    }
    EXPECT_EQ(scripts.setPathWater(paths), 0u);
}

TEST(EditorScenes, AMovedScriptModelIsKnownByWhereItsScriptPutIt) {
    const std::string key = ScriptModule::bakedModelKey("town1.lua", "SM_Env_Road_01.fbx", glm::vec3(120.344f, 0.02f, -53.1f));
    EXPECT_EQ(key, "town1.lua SM_Env_Road_01.fbx@12034,2,-5310");
    EXPECT_EQ(ScriptModule::bakedModelKey("town1.lua", "SM_Env_Road_01.fbx", glm::vec3(120.341f, 0.021f, -53.098f)), key)
        << "float noise under half a centimetre is the same place";
    EXPECT_NE(ScriptModule::bakedModelKey("town1.lua", "SM_Env_Road_01.fbx", glm::vec3(120.36f, 0.02f, -53.1f)), key) << "a tile 1.6 cm on";
    EXPECT_NE(ScriptModule::bakedModelKey("yard.lua", "SM_Env_Road_01.fbx", glm::vec3(120.344f, 0.02f, -53.1f)), key) << "another script's";
    EXPECT_NE(ScriptModule::bakedModelKey("town1.lua", "SM_Env_Road_02.fbx", glm::vec3(120.344f, 0.02f, -53.1f)), key) << "another model";
    // A script's light the same way: its script and where it put it (light.point's pos).
    EXPECT_EQ(ScriptModule::bakedLightKey("town1.lua", glm::vec3(1.2f, 4.1f, -0.5f)), "town1.lua light@120,410,-50");
    EXPECT_NE(ScriptModule::bakedLightKey("yard.lua", glm::vec3(1.2f, 4.1f, -0.5f)), "town1.lua light@120,410,-50");
    // With no game running there is nothing a script spawned.
    TempProject p("baked_project");
    put(p.dir / "scripts/game.lua", "");
    ScriptModule scripts((p.dir / "scripts").string());
    EXPECT_TRUE(scripts.bakeKeyOf(1).empty());
    EXPECT_FALSE(scripts.modelBakedAway(1));
    EXPECT_TRUE(scripts.scriptContent("town1.lua").models.empty());
}

// The real KD check (19 Dec): a road's Synty tiles lie on its grey road box; the editor deletes and moves them with it.
TEST(EditorScenes, ARoadTileLiesFlatOnItsRoadBoxAndAHouseDoesNot) {
    // KD's road box: 6 m wide, 40 m long, 0.5 m thick, its top at 0.02 m (town1.lua road()), turned 90 degrees.
    const glm::vec3 centre(100.0f, -0.23f, 20.0f), half(3.0f, 0.25f, 20.0f);
    const glm::quat turn = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    // A 5 m tile 3 cm over the top, along the turned road (its length runs along world x now).
    EXPECT_TRUE(ScriptModule::liesFlatOn(centre, turn, half, glm::vec3(110.0f, 0.05f, 17.5f), glm::vec3(115.0f, 0.12f, 22.5f)));
    // Past the road's end (world x 120 is its end; 125 is beyond).
    EXPECT_FALSE(ScriptModule::liesFlatOn(centre, turn, half, glm::vec3(122.5f, 0.05f, 17.5f), glm::vec3(127.5f, 0.12f, 22.5f)));
    // Off to the side: along the box's short way (world z), 6 m out.
    EXPECT_FALSE(ScriptModule::liesFlatOn(centre, turn, half, glm::vec3(110.0f, 0.05f, 24.5f), glm::vec3(115.0f, 0.12f, 29.5f)));
    // Too tall to be a surface: a house or a lamp post standing on it.
    EXPECT_FALSE(ScriptModule::liesFlatOn(centre, turn, half, glm::vec3(110.0f, 0.02f, 18.0f), glm::vec3(115.0f, ScriptModule::kDressingTall + 0.1f, 22.0f)));
    // Floating half a metre over it, or sunk under its top.
    EXPECT_FALSE(ScriptModule::liesFlatOn(centre, turn, half, glm::vec3(110.0f, 0.52f, 17.5f), glm::vec3(115.0f, 0.6f, 22.5f)));
    EXPECT_FALSE(ScriptModule::liesFlatOn(centre, turn, half, glm::vec3(110.0f, -0.3f, 17.5f), glm::vec3(115.0f, -0.2f, 22.5f)));
    // A tilted box (a ramp) has no flat top here.
    const glm::quat tilt = glm::angleAxis(glm::radians(10.0f), glm::vec3(1.0f, 0.0f, 0.0f));
    EXPECT_FALSE(ScriptModule::liesFlatOn(centre, tilt, half, glm::vec3(98.0f, 0.05f, 18.0f), glm::vec3(102.0f, 0.12f, 22.0f)));
    // With no game running no body has a look.
    TempProject p("dressing_project");
    put(p.dir / "scripts/game.lua", "");
    ScriptModule scripts((p.dir / "scripts").string());
    EXPECT_TRUE(scripts.bodyDressing(1).empty());
    EXPECT_EQ(scripts.dressedBody(1), 0u);
}

// G984 (shadow desktop, 20392d736): after Move into Scene the body count climbed 120 a second. A box moved into the scene
// stands where its script original stood, so its prefab copy's body had the original's key in removedBodies: every half
// second the take-out put it out of the world, and the copy, finding no body, made a new one. The saved edits act on the
// scripts' static bodies only; the copies' bodies are left alone.
// G984 round 2: a body taken out of the physics for an edit (setInWorld false) does not exist() but is kept and counted, so
// "remove it if it exists" left it behind for good (ScriptModule::dropPrefabBody, dropAssetBodies). remove() takes it.
TEST(EditorScenes, ATakenOutBodyIsRemovedForGoodNotKept) {
    khy::RigidWorld::Settings st;
    st.threads = 0;
    khy::RigidWorld world(st);
    khy::RigidWorld::BodyDesc box;
    box.motion = khy::RigidWorld::Motion::Static;
    box.halfExtents = glm::vec3(1.0f, 0.25f, 1.0f);
    const uint32_t body = world.add(box);
    world.setInWorld(body, false);
    EXPECT_FALSE(world.exists(body));
    EXPECT_EQ(world.bodyCount(), size_t(1)) << "kept while out, and counted";
    world.remove(body);
    EXPECT_EQ(world.bodyCount(), size_t(0)) << "removed for good";
    world.remove(body); // twice is nothing
    EXPECT_EQ(world.bodyCount(), size_t(0));
}

TEST(EditorScenes, ABoxMovedIntoTheSceneIsNotTakenOutWithItsScriptOriginal) {
    khy::RigidWorld::BodyDesc box;
    box.motion = khy::RigidWorld::Motion::Static;
    box.halfExtents = glm::vec3(2.0f, 0.25f, 1.0f);
    box.position = glm::vec3(12.0f, 0.25f, -3.0f);
    const std::set<std::string> removed = { ScriptModule::removedBodyKey(box.position, box.halfExtents) };
    // Ten half-second rounds of the take-out, with a copy that makes its body again when it has none
    // (updatePrefabBodies). The bodies in the world at the end, the taken-out ones counted (they are kept).
    auto rounds = [&](bool skipCopies) {
        khy::RigidWorld::Settings st;
        st.threads = 0;
        khy::RigidWorld world(st);
        const uint32_t original = world.add(box); // the script's road box
        khy::RigidWorld::BodyDesc crate = box;
        crate.motion = khy::RigidWorld::Motion::Dynamic;
        crate.mass = 1.0f;
        crate.position = glm::vec3(0.0f, 5.0f, 0.0f);
        const uint32_t moving = world.add(crate);
        uint32_t copy = world.add(box); // the scene's copy: the same place and size
        for (int round = 0; round < 10; ++round) {
            if (!world.exists(copy)) copy = world.add(box);
            const std::set<uint32_t> copies = skipCopies ? std::set<uint32_t>{ copy } : std::set<uint32_t>{};
            const std::set<uint32_t> theirs = ScriptModule::scriptStaticBodies(world, copies);
            EXPECT_FALSE(theirs.count(moving)) << "a moving body is not the scripts' to edit";
            std::vector<khy::RigidWorld::BodyBox> boxes;
            world.bodiesInBox(glm::vec3(-1e6f), glm::vec3(1e6f), boxes);
            for (const khy::RigidWorld::BodyBox& b : boxes)
                if (theirs.count(b.id) && removed.count(ScriptModule::removedBodyKey(b.center, b.halfExtents))) world.setInWorld(b.id, false);
        }
        EXPECT_FALSE(world.exists(original)) << "the script's original is taken out";
        if (skipCopies) {
            EXPECT_TRUE(world.exists(copy)) << "the scene's copy stands";
        }
        return world.bodyCount();
    };
    const size_t before = rounds(false), after = rounds(true);
    std::printf("bodies after 10 take-outs: %zu the old way, %zu now (3 to start)\n", before, after);
    EXPECT_GE(before, size_t(12)) << "the old way made a body a round (the climb)";
    EXPECT_EQ(after, size_t(3)) << "now the original, the crate and the copy's one body";
}
