#include "TestEnv.h"
#include "khy/AssetCatalog.h"
#include "khy/KnownPacks.h"
#include "khy/SpriteCatalog.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

void touch(const fs::path& p) {
    fs::create_directories(p.parent_path());
    std::ofstream(p) << "x";
}

fs::path freshDir(const char* name) {
    fs::path root = khy_test::tempRoot() / name;
    fs::remove_all(root);
    fs::create_directories(root);
    return root;
}

} // namespace

TEST(KnownPacks, KeyIgnoresDownloadSuffixVersionCaseAndPunctuation) {
    EXPECT_EQ(khy::packKey("POLYGON_Street_Racer"), "polygonstreetracer");
    EXPECT_EQ(khy::packKey("POLYGON_Street_Racer_SourceFiles_v3"), "polygonstreetracer");
    EXPECT_EQ(khy::packKey("PolygonStreetRacer"), "polygonstreetracer");
    EXPECT_EQ(khy::packKey("polygon street racer v2"), "polygonstreetracer");
    EXPECT_EQ(khy::packKey("POLYGON_Town (1)"), "polygontown");
    EXPECT_EQ(khy::packKey("INTERFACE_Apocalypse_HUD_Source_Sprites_v3"), "interfaceapocalypsehud");
    EXPECT_TRUE(khy::samePack("Farm Animals Animated  by Quaternius", "Farm_Animals_Animated_by_Quaternius"));
    // Numbers that are part of the name stay: UAL 1 and 2 are different packs.
    EXPECT_FALSE(khy::samePack("Universal Animation Library", "Universal Animation Library 2"));
    EXPECT_FALSE(khy::samePack("POLYGON_City", "POLYGON_City_Characters"));
    EXPECT_TRUE(khy::samePack("POLYGON_Dungeon_Pack", "POLYGON_Dungeon")); // as the Dungeon Pack unzips
    EXPECT_TRUE(khy::samePack("POLYGON_Pirate_Pack", "PolygonPirate"));
}

TEST(KnownPacks, EveryKnownPackHasAKindAFolderAndAUse) {
    for (const khy::KnownPack& p : khy::knownPacks()) {
        EXPECT_FALSE(p.kind.empty()) << p.name;
        EXPECT_TRUE(p.folder == "assets/synty" || p.folder == "assets/sprites") << p.name;
        EXPECT_FALSE(p.usedFor.empty()) << p.name;
        EXPECT_EQ(khy::knownPack(p.name), &p) << p.name; // names don't collide
    }
}

TEST(KnownPacks, FolderIsRecognisedByNameOrByItsFiles) {
    const fs::path root = freshDir("khy_known_packs_identify");
    touch(root / "POLYGON_Street_Racer_SourceFiles_v3/FBX/SM_Veh_Car_01.fbx");
    touch(root / "my racing stuff/Textures/Vehicles/PolygonStreetRacer_Veh_Tex_01_Race_Purple.png");
    touch(root / "my racing stuff/FBX/SM_Veh_Car_01.fbx");
    touch(root / "random models/SM_Thing.fbx");
    touch(root / "POLYGON_Western/PolygonStreetRacer_Veh_Tex_01_Race_Purple.png"); // named like a pack: taken by its name

    auto id = khy::identifyPackFolder((root / "POLYGON_Street_Racer_SourceFiles_v3").string());
    EXPECT_EQ(id.name, "POLYGON_Street_Racer");
    EXPECT_EQ(id.how, khy::PackIdentity::How::Name);
    id = khy::identifyPackFolder((root / "my racing stuff").string());
    EXPECT_EQ(id.name, "POLYGON_Street_Racer");
    EXPECT_EQ(id.how, khy::PackIdentity::How::Contents);
    id = khy::identifyPackFolder((root / "random models").string());
    EXPECT_EQ(id.name, "random models");
    EXPECT_EQ(id.how, khy::PackIdentity::How::Unknown);
    id = khy::identifyPackFolder((root / "POLYGON_Western").string());
    EXPECT_EQ(id.name, "POLYGON_Western"); // a pack the games do not know (Casino became one, G996)
    EXPECT_EQ(id.how, khy::PackIdentity::How::Unknown);
}

TEST(KnownPacks, CatalogNamesRenamedPacksAndOnlyPacksFindsThem) {
    const fs::path root = freshDir("khy_known_packs_catalog");
    touch(root / "Street Racer/Textures/PolygonStreetRacer_Veh_Tex_01_Race_Purple.png");
    touch(root / "Street Racer/FBX/SM_Veh_Car_Muscle_01.fbx");
    touch(root / "Synty/POLYGON_Nature_Source_Files_v2/Models/SM_Env_Tree_01.fbx"); // packs kept in a folder of their own
    touch(root / "POLYGON_Town/FBX/SM_Bld_Shop_01.fbx");

    khy::AssetCatalog all = khy::AssetCatalog::scan(root.string());
    ASSERT_NE(all.pack("POLYGON_Street_Racer"), nullptr);
    ASSERT_NE(all.pack("POLYGON_Nature"), nullptr);
    EXPECT_NE(all.pack("POLYGON_Nature_Source_Files"), nullptr); // as scenes save it
    EXPECT_NE(all.find("SM_Veh_Car_Muscle_01", { "POLYGON_Street_Racer" }), nullptr);

    khy::CatalogScanOptions only;
    only.onlyPacks = { "POLYGON_Street_Racer", "POLYGON_Nature" };
    khy::AssetCatalog some = khy::AssetCatalog::scan(root.string(), only);
    EXPECT_NE(some.pack("POLYGON_Street_Racer"), nullptr);
    EXPECT_NE(some.pack("POLYGON_Nature"), nullptr);
    EXPECT_EQ(some.pack("POLYGON_Town"), nullptr);
}

TEST(KnownPacks, FindsFilesInAPackWhateverItsFolderIsCalled) {
    const fs::path root = freshDir("khy_known_packs_files");
    touch(root / "UAL_2_unzipped/Unity/UAL2.fbx");
    touch(root / "Goblins/Assets/Synty/SidekickCharacters/Characters/GoblinFighters/GoblinFighter_01.sk");
    EXPECT_EQ(khy::findPackFolder(root.string(), "Universal Animation Library 2"), (root / "UAL_2_unzipped").string());
    EXPECT_EQ(khy::findFileInPack(root.string(), "Universal Animation Library 2", "UAL2.fbx"), (root / "UAL_2_unzipped" / "Unity" / "UAL2.fbx").string());
    EXPECT_EQ(khy::findPackFolder(root.string(), "SIDEKICK_Goblin_Fighters"), (root / "Goblins").string());
    EXPECT_EQ(khy::findPackFolder(root.string(), "POLYGON_Town"), "");
    EXPECT_EQ(khy::findFileInPack(root.string(), "Universal Animation Library 2", "UAL3.fbx"), "");
}

TEST(KnownPacks, AnalysisSaysWhatKindOfPackAFolderIs) {
    const fs::path root = freshDir("khy_known_packs_kinds");
    touch(root / "chars/SK_Chr_A.fbx");
    touch(root / "chars/SK_Chr_B.fbx");
    touch(root / "chars/Textures/atlas.png");
    touch(root / "anims/Animations/A_Run.fbx");
    touch(root / "anims/Animations/A_Walk.fbx");
    touch(root / "props/SM_Prop_Crate.fbx");
    touch(root / "ui/Sprites/ICON_Heart.png");
    touch(root / "ui/Sprites/SPR_Frame.png");
    touch(root / "music/track1.ogg");
    touch(root / "music/cover.png");
    touch(root / "music/track2.wav");
    touch(root / "unreal/Content/a.uasset");
    EXPECT_EQ(khy::analyzePackFolder((root / "chars").string()).kind(), "Characters");
    EXPECT_EQ(khy::analyzePackFolder((root / "anims").string()).kind(), "Animations");
    EXPECT_EQ(khy::analyzePackFolder((root / "props").string()).kind(), "Models");
    EXPECT_EQ(khy::analyzePackFolder((root / "ui").string()).kind(), "Sprites");
    EXPECT_EQ(khy::analyzePackFolder((root / "ui").string()).folder(), "assets/sprites");
    EXPECT_EQ(khy::analyzePackFolder((root / "music").string()).kind(), "Audio");
    EXPECT_EQ(khy::analyzePackFolder((root / "music").string()).folder(), "");
    EXPECT_EQ(khy::analyzePackFolder((root / "unreal").string()).kind(), "Unreal/Unity project");
    EXPECT_EQ(khy::analyzePackFolder((root / "nothing").string()).kind(), "Empty");
}

TEST(SpriteCatalog, FindsSpritesByNameInAnyLayout) {
    const fs::path root = freshDir("khy_sprite_catalog");
    touch(root / "INTERFACE_Apocalypse_HUD_Source_Sprites_v3/Source_Sprites/Sprites/Icons_Map/ICON_Map_Fire.png");
    touch(root / "INTERFACE_Apocalypse_HUD_Source_Sprites_v3/Source_Sprites/Sprites/.mayaSwatches/ICON_Map_Fire.png");
    touch(root / "my_icons/ICON_Map_Fire.png");
    touch(root / "my_icons/heart.png");
    touch(root / "my_icons/readme.txt");
    touch(root / "coin.png");

    const khy::SpriteCatalog c = khy::SpriteCatalog::scan(root.string());
    EXPECT_EQ(c.sprites.size(), 4u);
    const khy::Sprite* fire = c.find("ICON_Map_Fire", "INTERFACE_Apocalypse_HUD");
    ASSERT_NE(fire, nullptr);
    EXPECT_EQ(fire->pack, "INTERFACE_Apocalypse_HUD");
    EXPECT_EQ(fire->category, "Icons_Map");
    ASSERT_NE(c.find("ICON_Map_Fire", "my_icons"), nullptr);
    EXPECT_EQ(c.find("ICON_Map_Fire", "my_icons")->pack, "my_icons");
    ASSERT_NE(c.find("coin"), nullptr);
    EXPECT_EQ(c.find("coin")->pack, "sprites");
    EXPECT_EQ(c.find("readme"), nullptr);
    EXPECT_EQ(khy::SpriteCatalog::scan((root / "missing").string()).sprites.size(), 0u);
    EXPECT_TRUE(khy::isSpriteReference("sprite:coin"));
    EXPECT_FALSE(khy::isSpriteReference("ui/coin.png"));
}

// G996 (CB's G998 check): docs/ASSETS.md "What each game needs" says `khy_assets needs` prints its table from the
// engine, so the two may never differ: every game row names exactly the packs whose usedBy has that game (notes in
// brackets left out, names compared as samePack does), and every game the engine lists has a row.
TEST(KnownPacks, TheAssetsPageListsWhatEachGameNeedsAsTheEngineDoes) {
    std::ifstream in(std::string(KHY_SOURCE_DIR) + "/docs/ASSETS.md");
    ASSERT_TRUE(in) << "docs/ASSETS.md";
    std::map<std::string, std::vector<std::string>> page; // game -> packs
    std::string line;
    bool inTable = false;
    while (std::getline(in, line)) {
        if (line.rfind("## What each game needs", 0) == 0) inTable = true;
        else if (inTable && line.rfind("## ", 0) == 0) break;
        if (!inTable || line.rfind("| ", 0) != 0 || line.rfind("| Game", 0) == 0) continue;
        const size_t bar = line.find(" | ", 2);
        if (bar == std::string::npos) continue;
        const std::string game = line.substr(2, bar - 2);
        std::string packs = line.substr(bar + 3);
        if (packs.size() >= 2 && packs.compare(packs.size() - 2, 2, " |") == 0) packs.resize(packs.size() - 2);
        std::string plain; // without "(...)" notes, which may hold commas
        int depth = 0;
        for (char c : packs) {
            if (c == '(') ++depth;
            else if (c == ')') --depth;
            else if (depth == 0) plain += c;
        }
        std::vector<std::string>& names = page[game];
        size_t at = 0;
        while (at <= plain.size()) {
            size_t comma = plain.find(',', at);
            if (comma == std::string::npos) comma = plain.size();
            std::string name = plain.substr(at, comma - at);
            name.erase(0, name.find_first_not_of(' '));
            name.erase(name.find_last_not_of(' ') + 1);
            if (!name.empty()) names.push_back(name);
            at = comma + 1;
        }
    }
    ASSERT_FALSE(page.empty()) << "the table under '## What each game needs' was not found";

    std::map<std::string, std::vector<std::string>> engine;
    for (const khy::KnownPack& p : khy::knownPacks())
        for (const std::string& game : p.usedBy) engine[game].push_back(p.name);
    for (const auto& [game, packs] : engine) {
        auto row = page.find(game);
        ASSERT_NE(row, page.end()) << "docs/ASSETS.md has no row for " << game;
        for (const std::string& pack : packs) {
            const bool listed = std::any_of(row->second.begin(), row->second.end(), [&](const std::string& n) { return khy::samePack(n, pack); });
            EXPECT_TRUE(listed) << game << ": the engine prints " << pack << ", docs/ASSETS.md does not list it";
        }
        for (const std::string& name : row->second) {
            const bool known = std::any_of(packs.begin(), packs.end(), [&](const std::string& p) { return khy::samePack(name, p); });
            EXPECT_TRUE(known) << game << ": docs/ASSETS.md lists " << name << ", the engine does not print it";
        }
    }
    for (const auto& [game, names] : page) EXPECT_TRUE(engine.count(game)) << "docs/ASSETS.md row " << game << " is not in khy/KnownPacks";
}
