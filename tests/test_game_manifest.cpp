// Tests for khy::loadGameManifest — the game.json parser. Uses real
// temporary files on disk (via std::filesystem), not a mocked file
// interface, since parsing is cheap and this keeps the test exercising
// the exact same code path a real scan does.

#include "TestEnv.h"
#include "khy/GameManifest.h"
#include "khy/Layers.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;

namespace {

class GameManifestTest : public ::testing::Test {
protected:
    void SetUp() override {
        // Its own folder per test and per process (G630 rule): sharded runs ran every GameManifestTest in one
        // /tmp/khy_game_manifest_test, so one shard's TearDown deleted another's game.json (Windows suite-repeat, 13 Dec).
        const ::testing::TestInfo* info = ::testing::UnitTest::GetInstance()->current_test_info();
        root = khy_test::ownTemp(std::string("game_manifest_") + info->name());
        fs::remove_all(root);
        fs::create_directories(root);
    }
    void TearDown() override {
        fs::remove_all(root);
    }

    void writeGameJson(const std::string& content) {
        std::ofstream file(root / "game.json");
        file << content;
    }

    fs::path root;
};

} // namespace

TEST_F(GameManifestTest, ParsesAllFieldsCorrectly) {
    writeGameJson(R"({
        "id": "com.test.full",
        "title": "Full Manifest",
        "description": "A complete example",
        "version": "1.2.3",
        "icon": "icon.png",
        "banner": "banner.png",
        "tags": ["one", "two"],
        "engine_version": "0.1.0",
        "modules": ["Cube", "Grid"],
        "startScene": "level_1"
    })");

    khy::GameManifest manifest = khy::loadGameManifest(root.string());
    EXPECT_EQ(manifest.startScene, "level_1");

    EXPECT_EQ(manifest.id, "com.test.full");
    EXPECT_EQ(manifest.title, "Full Manifest");
    EXPECT_EQ(manifest.description, "A complete example");
    EXPECT_EQ(manifest.version, "1.2.3");
    EXPECT_EQ(manifest.icon, "icon.png");
    EXPECT_EQ(manifest.banner, "banner.png");
    EXPECT_EQ(manifest.engineVersion, "0.1.0");
    ASSERT_EQ(manifest.tags.size(), 2u);
    EXPECT_EQ(manifest.tags[0], "one");
    EXPECT_EQ(manifest.tags[1], "two");
    ASSERT_EQ(manifest.modules.size(), 2u);
    EXPECT_EQ(manifest.modules[0], "Cube");
    EXPECT_EQ(manifest.sourcePath, root.string());
}

TEST_F(GameManifestTest, MinimalManifestUsesDefaults) {
    writeGameJson(R"({"id": "com.test.minimal", "title": "Minimal"})");

    khy::GameManifest manifest = khy::loadGameManifest(root.string());

    EXPECT_EQ(manifest.id, "com.test.minimal");
    EXPECT_EQ(manifest.title, "Minimal");
    EXPECT_EQ(manifest.version, "0.1.0") << "version should default when omitted";
    EXPECT_TRUE(manifest.description.empty());
    EXPECT_TRUE(manifest.tags.empty());
    EXPECT_TRUE(manifest.modules.empty());
}

TEST_F(GameManifestTest, MissingFileThrows) {
    // Don't even write game.json — root/game.json genuinely doesn't exist.
    EXPECT_THROW(khy::loadGameManifest(root.string()), std::runtime_error);
}

TEST_F(GameManifestTest, InvalidJsonThrows) {
    writeGameJson("{ this is not valid json");
    EXPECT_THROW(khy::loadGameManifest(root.string()), std::runtime_error);
}

TEST_F(GameManifestTest, MissingIdThrows) {
    writeGameJson(R"({"title": "No Id"})");
    EXPECT_THROW(khy::loadGameManifest(root.string()), std::runtime_error);
}

TEST_F(GameManifestTest, EmptyIdThrows) {
    writeGameJson(R"({"id": "", "title": "Empty Id"})");
    EXPECT_THROW(khy::loadGameManifest(root.string()), std::runtime_error);
}

TEST_F(GameManifestTest, MissingTitleThrows) {
    writeGameJson(R"({"id": "com.test.notitle"})");
    EXPECT_THROW(khy::loadGameManifest(root.string()), std::runtime_error);
}

TEST_F(GameManifestTest, NonStringIdThrows) {
    // A manifest where "id" is present but the wrong type (e.g. a number)
    // — malformed input from a game folder shouldn't crash the parser
    // with a JSON library type-mismatch exception; it should fail the
    // same clear way a missing id does.
    writeGameJson(R"({"id": 12345, "title": "Wrong Type"})");
    EXPECT_THROW(khy::loadGameManifest(root.string()), std::runtime_error);
}

TEST_F(GameManifestTest, NonArrayTagsAreIgnoredNotCrashed) {
    // "tags" present but malformed (a string instead of an array) should
    // degrade gracefully — tags end up empty — rather than throw, since
    // tags aren't required for a manifest to be usable.
    writeGameJson(R"({"id": "com.test.badtags", "title": "Bad Tags", "tags": "not an array"})");
    khy::GameManifest manifest = khy::loadGameManifest(root.string());
    EXPECT_TRUE(manifest.tags.empty());
}

// 148b: a game's own defaults for the player's settings (game.json "settings"): between the hardware target's and the player's.
#include "khy/EngineSettings.h"

TEST_F(GameManifestTest, TheGamesOwnSettingsSitBetweenTheTargetsAndThePlayers) {
    writeGameJson(R"({"id": "com.test.s", "title": "S", "settings": {"graphics": {"msaa": 2}, "performance": {"dynamicResolution": true}}})");
    const khy::GameManifest manifest = khy::loadGameManifest(root.string());
    ASSERT_FALSE(manifest.settingsJson.empty());
    const khy::EngineSettings target; // the engine's own defaults stand for the hardware target here
    ASSERT_EQ(target.graphics.msaa, 4);
    const khy::EngineSettings game = khy::settingsFromJson(manifest.settingsJson, target);
    EXPECT_EQ(game.graphics.msaa, 2) << "the game's default";
    EXPECT_TRUE(game.performance.dynamicResolution);
    EXPECT_EQ(game.graphics.shadowResolution, target.graphics.shadowResolution) << "what it does not say stays as the target has it";
    // the player's saved file wins over the game's default: settingsFromJson with the game's settings as the defaults
    const khy::EngineSettings player = khy::settingsFromJson(R"({"graphics": {"msaa": 8}})", game);
    EXPECT_EQ(player.graphics.msaa, 8);
    EXPECT_TRUE(player.performance.dynamicResolution) << "and what the file leaves out keeps the game's default";
}

TEST_F(GameManifestTest, NoSettingsMeansNone) {
    writeGameJson(R"({"id": "com.test.n", "title": "N", "settings": "nope"})");
    EXPECT_TRUE(khy::loadGameManifest(root.string()).settingsJson.empty());
}

// A game says how deep its bodies may sit in each other (Game settings > Physics); without it the engine's own stands.
TEST_F(GameManifestTest, AGamesAllowedOverlapIsReadAndKeptInRange) {
    writeGameJson(R"({"id": "com.test.p", "title": "P", "physics": {"overlapAllowed": 0.001}})");
    EXPECT_FLOAT_EQ(khy::loadGameManifest(root.string()).overlapAllowed, 0.001f);
    writeGameJson(R"({"id": "com.test.p", "title": "P", "physics": {"solverSpeedRounds": 10, "solverPushRounds": 6}})");
    EXPECT_EQ(khy::loadGameManifest(root.string()).solverSpeedRounds, 10);
    EXPECT_EQ(khy::loadGameManifest(root.string()).solverPushRounds, 6);
    EXPECT_FLOAT_EQ(khy::loadGameManifest(root.string()).overlapAllowed, -1.0f); // not said
    writeGameJson(R"({"id": "com.test.p", "title": "P", "physics": {"overlapAllowed": 3}})");
    EXPECT_FLOAT_EQ(khy::loadGameManifest(root.string()).overlapAllowed, 0.05f); // never more than 5 cm
    writeGameJson(R"({"id": "com.test.p", "title": "P", "physics": {"overlapAllowed": "tight"}})");
    EXPECT_LT(khy::loadGameManifest(root.string()).overlapAllowed, 0.0f); // not a number: not said
    writeGameJson(R"({"id": "com.test.p", "title": "P"})");
    EXPECT_LT(khy::loadGameManifest(root.string()).overlapAllowed, 0.0f);
}

// Kees 2026-11-26: layers named per project, and a table of which layers touch; any system checks a layer with one AND.
// G389: a FEMFX game's ground gets Jolt bodies unless game.json turns it off (Game settings > Breaking).
TEST_F(GameManifestTest, TheGroundCollidesUnlessTheGameSaysNot) {
    writeGameJson(R"({"id": "com.test.p", "title": "P"})");
    EXPECT_TRUE(khy::loadGameManifest(root.string()).terrainCollision);
    writeGameJson(R"({"id": "com.test.p", "title": "P", "physics": {"terrainCollision": false}})");
    EXPECT_FALSE(khy::loadGameManifest(root.string()).terrainCollision);
    writeGameJson(R"({"id": "com.test.p", "title": "P", "physics": {"terrainCollision": "no"}})");
    EXPECT_TRUE(khy::loadGameManifest(root.string()).terrainCollision); // not a true/false: not said
}

// G470: rubble touches rubble unless game.json says not (Game settings > Physics).
TEST_F(GameManifestTest, CrumbsTouchCrumbsUnlessTheGameSaysNot) {
    writeGameJson(R"({"id": "com.test.p", "title": "P"})");
    EXPECT_TRUE(khy::loadGameManifest(root.string()).crumbsTouchCrumbs);
    writeGameJson(R"({"id": "com.test.p", "title": "P", "physics": {"crumbsTouchCrumbs": false}})");
    EXPECT_FALSE(khy::loadGameManifest(root.string()).crumbsTouchCrumbs);
    writeGameJson(R"({"id": "com.test.p", "title": "P", "physics": {"crumbsTouchCrumbs": 0}})");
    EXPECT_TRUE(khy::loadGameManifest(root.string()).crumbsTouchCrumbs); // not a true/false: not said
}

TEST_F(GameManifestTest, LayersAndThePairsThatNeverTouch) {
    writeGameJson(R"({ "id": "com.test.layers", "title": "L", "collisionLayers": ["Default", "Player", "Walls", "Debris"], "layerPairsOff": [["Debris", "Player"], ["bad"]] })");
    const khy::GameManifest m = khy::loadGameManifest(root.string());
    ASSERT_EQ(m.collisionLayers.size(), 4u);
    ASSERT_EQ(m.layerPairsOff.size(), 1u); // the broken pair is left out
    const uint32_t player = khy::layers::maskOf({ "Player" }, m.collisionLayers);
    const uint32_t walls = khy::layers::maskOf({ "Walls" }, m.collisionLayers);
    const uint32_t debris = khy::layers::maskOf({ "Debris" }, m.collisionLayers);
    EXPECT_EQ(player, 2u);
    EXPECT_EQ(walls, 4u);
    // Debris and the player pass through each other, both ways; everything else touches.
    EXPECT_EQ(khy::layers::touchesByDefault(debris, m.collisionLayers, m.layerPairsOff) & player, 0u);
    EXPECT_EQ(khy::layers::touchesByDefault(player, m.collisionLayers, m.layerPairsOff) & debris, 0u);
    EXPECT_NE(khy::layers::touchesByDefault(player, m.collisionLayers, m.layerPairsOff) & walls, 0u);
    EXPECT_TRUE(khy::layers::pairedOff("Player", "Debris", m.layerPairsOff));
    EXPECT_FALSE(khy::layers::pairedOff("Player", "Walls", m.layerPairsOff));
    // No table: everything touches, as before.
    EXPECT_EQ(khy::layers::touchesByDefault(debris, m.collisionLayers, {}), ~0u);
}

// The camera's see-through cuts only the layers named in game.json "seeThroughLayers" (the editor's Camera page).
TEST_F(GameManifestTest, SeeThroughLayersAreNamed) {
    writeGameJson(R"({ "id": "com.test.see", "title": "S", "collisionLayers": ["Default", "Player", "Walls"], "seeThroughLayers": ["Walls", 3] })");
    const khy::GameManifest m = khy::loadGameManifest(root.string());
    ASSERT_EQ(m.seeThroughLayers.size(), 1u); // the number is left out
    EXPECT_EQ(khy::layers::maskOf(m.seeThroughLayers, m.collisionLayers), 4u);
}

// The load screen's tips (khy/LoadingTips.h): game.json "loading", edited in the editor's Game settings > Loading screen.
TEST_F(GameManifestTest, TheLoadScreensTipsAreTheGamesOwn) {
    writeGameJson(R"({ "id": "t", "title": "T", "loading": { "tips": ["Steel pays more", "", 7, "Mind the nails"], "tipSeconds": 100 } })");
    const khy::GameManifest m = khy::loadGameManifest(root.string());
    ASSERT_EQ(m.loadingTips.size(), 2u) << "empty and non-text tips are left out";
    EXPECT_EQ(m.loadingTips[1], "Mind the nails");
    EXPECT_FLOAT_EQ(m.loadingTipSeconds, 60.0f) << "kept in range";
    writeGameJson(R"({ "id": "t", "title": "T" })");
    const khy::GameManifest none = khy::loadGameManifest(root.string());
    EXPECT_TRUE(none.loadingTips.empty());
    EXPECT_FLOAT_EQ(none.loadingTipSeconds, 0.0f);
}

// A packaged build (the Android APK) has game.json only as marketplace/<game>/game.json: the game's own folder has none, and the
// manifest (and its "settings" defaults) was never read there.
TEST(GameManifest, CurrentProjectFallsBackToTheMarketplaceCopy) {
    namespace fs = std::filesystem;
    const fs::path root = khy_test::ownTemp("manifest_fallback"); // G630: not shared with another shard
    fs::remove_all(root);
    fs::create_directories(root / "marketplace" / "zgame");
    fs::create_directories(root / "games" / "zgame" / "scripts");
    {
        std::ofstream(root / "marketplace" / "zgame" / "game.json") << R"({"id":"x.zgame","title":"Z Game","settings":{"graphics":{"bloom":false}}})";
    }
    const fs::path before = fs::current_path();
    fs::current_path(root);
    const khy::GameManifest m = khy::currentProjectManifest("games/zgame");
    fs::current_path(before);
    EXPECT_EQ(m.title, "Z Game");
    EXPECT_NE(m.settingsJson.find("bloom"), std::string::npos);
}

// G718 (G269): a scripts-folder run (KHY_SCRIPTS_DIR=games/scribble_dungeon/scripts) reads the game.json one folder up, so
// a 2D Lua game's proof run is a 2D game (no Jolt, no 3D player over nothing for the spawn guard to stop).
TEST(GameManifest, GameFolderOfAScriptsRun) {
    namespace fs = std::filesystem;
    const fs::path root = khy_test::ownTemp("manifest_scripts_run");
    fs::remove_all(root);
    fs::create_directories(root / "games" / "flat" / "scripts");
    fs::create_directories(root / "loose" / "scripts");
    {
        std::ofstream(root / "games" / "flat" / "game.json") << R"({"id":"x.flat","title":"Flat","tags":["2d"]})";
    }
    const std::string scripts = (root / "games" / "flat" / "scripts").string();
    EXPECT_EQ(fs::path(khy::gameFolderOfScripts(scripts)), root / "games" / "flat");
    EXPECT_EQ(fs::path(khy::gameFolderOfScripts(scripts + "/")), root / "games" / "flat") << "a trailing slash";
    EXPECT_EQ(khy::gameFolderOfScripts((root / "loose" / "scripts").string()), "") << "no game.json one up";
    EXPECT_EQ(khy::gameFolderOfScripts(""), "");
    const khy::GameManifest m = khy::currentProjectManifest(khy::gameFolderOfScripts(scripts));
    if (!std::getenv("KHY_PROJECT_DIR")) {
        EXPECT_EQ(m.title, "Flat");
        EXPECT_NE(std::find(m.tags.begin(), m.tags.end(), "2d"), m.tags.end()) << "the 2D tag reaches the program";
    }
}

// G694: a game says how real time becomes ticks (game.json "physics"); left out, the engine's own.
TEST_F(GameManifestTest, TheGamesTicks) {
    writeGameJson(R"({"id": "t", "title": "T", "physics": {"catchUpSteps": 6, "stepMode": "variable", "maxStep": 0.5}})");
    khy::GameManifest m = khy::loadGameManifest(root.string());
    EXPECT_EQ(m.catchUpSteps, 6);
    EXPECT_EQ(m.stepMode, "variable");
    EXPECT_FLOAT_EQ(m.maxStep, 0.1f); // clamped
    writeGameJson(R"({"id": "t", "title": "T", "physics": {"stepMode": "sideways"}})");
    m = khy::loadGameManifest(root.string());
    EXPECT_EQ(m.catchUpSteps, 0);
    EXPECT_EQ(m.stepMode, "fixed");
    EXPECT_NEAR(m.maxStep, 1.0f / 30.0f, 1e-6f);
}

// The editor's scene list names the levels scripts build from level files (KD, Kees 19 Dec: "I have no idea how you get to
// those scenes"): game.json "levels", with the scripts that build each and the option that starts a run there.
TEST_F(GameManifestTest, TheLevelsScriptsBuildAreListed) {
    writeGameJson(R"({"id": "com.test.l", "title": "L", "levels": [
        {"name": "site", "label": "Job site", "file": "levels/site.level.json", "builtBy": "game.lua", "option": "level=site"},
        {"name": "yard", "file": "levels/yard.level.json", "builtBy": ["yard.lua", "yard_dressing.lua"]},
        {"name": "", "file": "levels/none.level.json"},
        {"name": "nofile"},
        "not an entry",
        {"name": "odd", "file": "levels/odd.level.json", "builtBy": 3, "option": "=x"}
    ]})");
    const khy::GameManifest m = khy::loadGameManifest(root.string());
    ASSERT_EQ(m.levels.size(), 3u);
    EXPECT_EQ(m.levels[0].name, "site");
    EXPECT_EQ(m.levels[0].label, "Job site");
    EXPECT_EQ(m.levels[0].file, "levels/site.level.json");
    ASSERT_EQ(m.levels[0].builtBy.size(), 1u);
    EXPECT_EQ(m.levels[0].builtBy[0], "game.lua");
    EXPECT_EQ(m.levels[0].optionName, "level");
    EXPECT_EQ(m.levels[0].optionValue, "site");
    EXPECT_EQ(m.levels[1].label, "yard"); // no label: its name
    ASSERT_EQ(m.levels[1].builtBy.size(), 2u);
    EXPECT_EQ(m.levels[1].builtBy[1], "yard_dressing.lua");
    EXPECT_TRUE(m.levels[1].optionName.empty());
    EXPECT_TRUE(m.levels[2].builtBy.empty()); // not a name or a list: none
    EXPECT_TRUE(m.levels[2].optionName.empty()); // "=x" names no option
    writeGameJson(R"({"id": "com.test.l", "title": "L", "levels": "site"})");
    EXPECT_TRUE(khy::loadGameManifest(root.string()).levels.empty());
}

// U2: a game opened from the launcher (KHY_PROJECT_DIR) is called by its own name, never by the program it runs in ("Starter
// Game"), also when its game.json is missing or broken: its folder's name stands in. Without KHY_PROJECT_DIR nothing changes.
TEST(GameManifest, AnOpenedGameWithABrokenGameJsonIsCalledByItsFolder) {
    namespace fs = std::filesystem;
    const fs::path root = khy_test::ownTemp("manifest_opened_name");
    fs::remove_all(root);
    fs::create_directories(root / "Lost Game");
    fs::create_directories(root / "Broken Game");
    { std::ofstream(root / "Broken Game" / "game.json") << "{ \"title\": "; } // cut off
    {
        const khy_test::ScopedEnv opened("KHY_PROJECT_DIR", (root / "Lost Game").string());
        EXPECT_EQ(khy::currentProjectManifest("").title, "Lost Game") << "no game.json";
    }
    {
        const khy_test::ScopedEnv opened("KHY_PROJECT_DIR", (root / "Broken Game").string() + "/");
        EXPECT_EQ(khy::currentProjectManifest("").title, "Broken Game") << "a broken game.json, the path with a trailing slash";
    }
    {
        const khy_test::ScopedEnv none("KHY_PROJECT_DIR", "");
        EXPECT_EQ(khy::currentProjectManifest((root / "Lost Game").string()).title, "") << "not opened from the launcher: as before";
    }
    fs::remove_all(root);
}
