// The game's packs (ENG-G14, khy/Mods.h): scan, choices, what mounts.

#include "TestEnv.h"
#include "khy/Mods.h"
#include "khy/modules/ScriptModule.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

void write(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p) << text;
}

} // namespace

TEST(Mods, ScanChoicesAndPackFiles) {
    const fs::path dir = khy_test::tempRoot() / "khy_test_mods";
    fs::remove_all(dir);
    write(dir / "mods/a/pack.json", R"({"id":"a","title":"A","version":"1.0.0"})");
    write(dir / "mods/a/scripts/Extra.lua", "print('a')");
    write(dir / "mods/b/pack.json", R"({"id":"b","title":"B","version":"1.0.0","dependencies":["a >= 2.0"]})");
    write(dir / "mods/broken/pack.json", "{ not json");
    khy::Mods mods;
    mods.scan(dir);
    EXPECT_EQ(mods.found.size(), 2u);
    EXPECT_FALSE(mods.problems.empty()) << "the broken pack.json is reported, not fatal";
    EXPECT_TRUE(mods.mounted("a"));
    EXPECT_FALSE(mods.mounted("b"));
    EXPECT_NE(mods.whyNot("b").find('a'), std::string::npos) << mods.whyNot("b");
    EXPECT_EQ(mods.packFile("scripts/extra.lua"), dir / "mods/a/scripts/Extra.lua") << "any case";

    mods.list.setEnabled("a", false);
    mods.resolve();
    EXPECT_FALSE(mods.mounted("a"));
    EXPECT_TRUE(mods.packFile("scripts/extra.lua").empty());
    ASSERT_TRUE(mods.save());
    khy::Mods again;
    again.scan(dir);
    EXPECT_FALSE(again.mounted("a")) << "mods.json kept the choice";
    fs::remove_all(dir);
}

// A pack's models, sounds, scenes and UI files replace the game's by their
// path in the game's folder; what a pack's document lacks comes from the
// game; the player's order decides between two packs.
TEST(Mods, PacksReplaceTheGamesFilesInThePlayersOrder) {
    const fs::path dir = khy_test::tempRoot() / "khy_test_mod_files";
    fs::remove_all(dir);
    write(dir / "scripts/game.lua", "");
    write(dir / "scripts/hud.rml", "<rml/>");
    write(dir / "scripts/hud.rcss", "body{}");
    write(dir / "models/axe.glb", "game");
    write(dir / "mods/a/pack.json", R"({"id":"a","title":"A","version":"1.0.0"})");
    write(dir / "mods/a/Models/Axe.glb", "a");
    write(dir / "mods/a/sounds/hit.wav", "a");
    write(dir / "mods/a/scripts/hud.rml", "<rml>a</rml>");
    write(dir / "mods/a/scenes/arena.scene.json", "{}");
    write(dir / "mods/b/pack.json", R"({"id":"b","title":"B","version":"1.0.0"})");
    write(dir / "mods/b/models/axe.glb", "b");

    khy::ScriptModule scripts((dir / "scripts").string());
    khy::Mods& mods = scripts.mods();
    mods.scan(dir);
    mods.list.move("b", 0);
    mods.list.move("a", 1); // a after b: a's axe wins
    mods.resolve();
    const fs::path own = dir / "models/axe.glb";
    EXPECT_EQ(scripts.gameFile("models/axe.glb", own), dir / "mods/a/Models/Axe.glb");
    EXPECT_EQ(scripts.gameFile("sounds/hit.wav", dir / "sounds/hit.wav"), dir / "mods/a/sounds/hit.wav") << "a file only the pack has";
    EXPECT_EQ(scripts.gameFile("models/none.glb", dir / "models/none.glb"), dir / "models/none.glb");

    // UI: the game's document is replaced; the pack's document finds the game's style sheet.
    EXPECT_EQ(fs::path(scripts.uiFile((dir / "scripts/hud.rml").string())), dir / "mods/a/scripts/hud.rml");
    EXPECT_EQ(fs::path(scripts.uiFile((dir / "mods/a/scripts/hud.rcss").string())), dir / "scripts/hud.rcss");

    // The player puts b last: b's axe wins. Turned off: the game's again.
    mods.list.move("b", 1);
    mods.resolve();
    EXPECT_EQ(scripts.gameFile("models/axe.glb", own), dir / "mods/b/models/axe.glb");
    mods.list.setEnabled("a", false);
    mods.list.setEnabled("b", false);
    mods.resolve();
    EXPECT_EQ(scripts.gameFile("models/axe.glb", own), own);
    EXPECT_EQ(scripts.uiFile((dir / "scripts/hud.rml").string()), (dir / "scripts/hud.rml").string());
    fs::remove_all(dir);
}

// BUG-098: models.load and the engine's loadAsset find a model the same way, including in a scripts folder
// that is somewhere else (KHY_SCRIPTS_DIR) and through a "scripts/..." path.
TEST(Mods, AssetPathsResolveInTheScriptsFolderToo) {
    const fs::path dir = khy_test::tempRoot() / "khy_test_asset_files";
    fs::remove_all(dir);
    write(dir / "proof/models/head.glb", "x");    // the scripts folder's own models/
    write(dir / "models/crate.glb", "x");         // the game's folder (the one holding the scripts folder)
    write(dir / "proof/hlod/city.obj", "x");
    khy::ScriptModule scripts((dir / "proof").string());

    const auto head = scripts.assetFiles("models/head.glb");
    ASSERT_EQ(head.size(), 1u);
    EXPECT_EQ(head[0], (dir / "proof/models/head.glb").lexically_normal());
    const auto crate = scripts.assetFiles("models/crate.glb");
    ASSERT_FALSE(crate.empty());
    EXPECT_EQ(crate[0], (dir / "models/crate.glb").lexically_normal());
    const auto city = scripts.assetFiles("scripts/hlod/city.obj");
    ASSERT_EQ(city.size(), 1u);
    EXPECT_EQ(city[0], (dir / "proof/hlod/city.obj").lexically_normal());
    EXPECT_TRUE(scripts.assetFiles("models/none.glb").empty());
    EXPECT_TRUE(scripts.assetFiles("../outside.glb").empty());
    fs::remove_all(dir);
}

// A baked wreck keeps its textures' absolute paths from the PC that baked it; another machine finds them under its own folders
// (the phone's flat white Synty walls: "material texture /media/gaming-1/.../runtime/assets/synty/... not found").
TEST(TextureRelocation, AnAbsolutePathFromAnotherMachineGivesRelativeCandidates) {
    const auto rel = khy::relocatedTexturePaths("/media/gaming-1/khymera-engine-builds/play-destruction/runtime/assets/synty/PolygonTown/Textures/Wall.png");
    ASSERT_GE(rel.size(), 1u); // the "/assets/" candidate is the same here, so it is listed once
    EXPECT_EQ(rel[0], "assets/synty/PolygonTown/Textures/Wall.png"); // after the last /runtime/
    EXPECT_TRUE(khy::relocatedTexturePaths("assets/synty/Wall.png").empty()) << "a relative path stays as it is";
    const auto win = khy::relocatedTexturePaths("D:\\games\\kd\\runtime\\assets\\x.png");
    ASSERT_FALSE(win.empty());
    EXPECT_EQ(win[0], "assets/x.png");
    const auto game = khy::relocatedTexturePaths("/home/u/khymera/games/kreative_destruction/assets/textures/Wood.png");
    ASSERT_FALSE(game.empty());
    EXPECT_EQ(game[0], "assets/textures/Wood.png");
}
