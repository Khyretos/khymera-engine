#include "khy/AssetCatalog.h"
#include "khy/KnownPacks.h"
#include "TestEnv.h"

#include <gtest/gtest.h>

#include <regex>
#include <vector>

#include <cstdlib>
#include <string>

#include <filesystem>
#include <fstream>
#include <algorithm>
#include <cctype>

namespace {
// setenv/unsetenv are POSIX; Windows has _putenv_s ("" removes it).
void setEnv(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    if (value.empty()) unsetenv(name);
    else setenv(name, value.c_str(), 1);
#endif
}
} // namespace

namespace fs = std::filesystem;

namespace {
void touch(const fs::path& p) {
    fs::create_directories(p.parent_path());
    std::ofstream(p) << "x";
}

// Mirrors the layout the user actually got when extracting their packs
// (see HARDWARE_TESTS / session notes): packs side by side, no
// _SourceFiles, Town keeps meshes in "FBX", both ship OBJ duplicates.
fs::path makeUserLayout() {
    fs::path root = khy_test::ownTemp("khy_catalog_user");
    fs::remove_all(root);
    touch(root / "POLYGON_Prototype/Characters/SK_Character_Dummy_Male_01.fbx");
    touch(root / "POLYGON_Prototype/Characters/SM_Chr_Attach_Male_Hair_01.fbx");
    touch(root / "POLYGON_Prototype/StaticMeshes/SM_Prop_Crate_01.fbx");
    touch(root / "POLYGON_Prototype/StaticMeshes/SM_Buildings_Wall_5x3_01.fbx");
    touch(root / "POLYGON_Prototype/StaticMeshes/SM_Generic_Tree_01.fbx");
    touch(root / "POLYGON_Prototype/OBJ/SM_Prop_Crate_01.obj");      // duplicate of the FBX
    touch(root / "POLYGON_Prototype/OBJ/SM_Prop_OnlyObj_01.obj");     // OBJ-only asset
    touch(root / "POLYGON_Prototype/Demonstration.fbx");
    touch(root / "POLYGON_Prototype/Textures/PolygonPrototype_Texture_01_Emission.png");
    touch(root / "POLYGON_Prototype/Textures/PolygonPrototype_Texture_01.png");
    touch(root / "POLYGON_Prototype/Textures/PolygonPrototype_Texture_02.png");
    touch(root / "POLYGON_Prototype/Textures/PolygonPrototype_Texture_Grid_01.png");
    touch(root / "POLYGON_Town/Characters/SK_Character_Father_01.fbx");
    touch(root / "POLYGON_Town/FBX/SM_Bld_House_01.fbx");
    touch(root / "POLYGON_Town/FBX/SM_Veh_Car_01.fbx");
    touch(root / "POLYGON_Town/OBJ/SM_Bld_House_01.obj");
    touch(root / "POLYGON_Town/Textures/PolygonTown_Texture_01_A.png");
    touch(root / "POLYGON_Town/Textures/PolygonTown_Window_Normal.png");
    touch(root / "synty_assets_folder.txt");
    return root;
}
} // namespace

TEST(AssetCatalog, FindsSideBySidePacks) {
    fs::path root = makeUserLayout();
    auto c = khy::AssetCatalog::scan(root.string());
    ASSERT_EQ(c.packs.size(), 2u);
    EXPECT_EQ(c.packs[0].name, "POLYGON_Prototype");
    EXPECT_EQ(c.packs[1].name, "POLYGON_Town");
    EXPECT_EQ(c.packs[0].assetCount, 7u); // 5 fbx + 1 obj-only + Demonstration
    EXPECT_EQ(c.packs[1].assetCount, 3u);
    fs::remove_all(root);
}

TEST(AssetCatalog, OnlyPacksSkipsTheRest) {
    fs::path root = makeUserLayout();
    khy::CatalogScanOptions o;
    o.onlyPacks = { "POLYGON_Town", "NotThere" };
    auto c = khy::AssetCatalog::scan(root.string(), o);
    ASSERT_EQ(c.packs.size(), 1u);
    EXPECT_EQ(c.packs[0].name, "POLYGON_Town");
    EXPECT_NE(c.find("SM_Bld_House_01"), nullptr);
    EXPECT_EQ(c.find("SM_Prop_Crate_01"), nullptr);
    // A root that is itself one pack isn't filtered away.
    o.onlyPacks = { "Something_Else" };
    EXPECT_EQ(khy::AssetCatalog::scan((root / "POLYGON_Town").string(), o).packs.size(), 1u);
    fs::remove_all(root);
}

TEST(AssetCatalog, PackNamesWithoutTheDownloadSuffix) {
    EXPECT_EQ(khy::packBaseName("POLYGON_Street_Racer_SourceFiles_v3"), "POLYGON_Street_Racer");
    EXPECT_EQ(khy::packBaseName("POLYGON_Nature_Source_Files_v2"), "POLYGON_Nature");
    EXPECT_EQ(khy::packBaseName("PolygonTown_Source_Files"), "PolygonTown");
    EXPECT_EQ(khy::packBaseName("POLYGON_WaterGuns_Unreal_SourceFiles_v2"), "POLYGON_WaterGuns");
    EXPECT_EQ(khy::packBaseName("SIDEKICK_Starter_Unreal_v1_0_0"), "SIDEKICK_Starter");
    EXPECT_EQ(khy::packBaseName("POLYGON_Town (1)"), "POLYGON_Town");
    EXPECT_EQ(khy::packBaseName("POLYGON_Town"), "POLYGON_Town");
    EXPECT_EQ(khy::packBaseName("Farm Animals Animated  by Quaternius"), "Farm Animals Animated  by Quaternius");
    // Packs extracted as they were downloaded: found by their short names.
    fs::path root = khy_test::ownTemp("khy_catalog_download_names");
    fs::remove_all(root);
    touch(root / "POLYGON_Street_Racer_SourceFiles_v3/FBX/SM_Prop_Sign_Start_01.fbx");
    touch(root / "POLYGON_Nature_Source_Files_v2/FBX/SM_Tree_Pine_01.fbx");
    touch(root / "POLYGON_Town_SourceFiles_v5/FBX/SM_Bld_House_01.fbx");
    khy::CatalogScanOptions o;
    o.onlyPacks = { "POLYGON_Street_Racer", "POLYGON_Nature" };
    auto c = khy::AssetCatalog::scan(root.string(), o);
    ASSERT_EQ(c.packs.size(), 2u);
    EXPECT_EQ(c.packs[0].name, "POLYGON_Nature");
    EXPECT_EQ(c.packs[1].name, "POLYGON_Street_Racer");
    EXPECT_NE(c.find("SM_Prop_Sign_Start_01", { "POLYGON_Street_Racer" }), nullptr);
    EXPECT_NE(c.pack("POLYGON_Nature_Source_Files_v2"), nullptr); // a scene that saved the folder name
    EXPECT_EQ(c.find("SM_Bld_House_01"), nullptr);
    fs::remove_all(root);
}

TEST(AssetCatalog, PrefersFbxOverObjDuplicates) {
    fs::path root = makeUserLayout();
    auto c = khy::AssetCatalog::scan(root.string());
    auto crates = c.filter("POLYGON_Prototype", "", "crate");
    ASSERT_EQ(crates.size(), 1u);
    EXPECT_EQ(fs::path(crates[0]->path).extension(), ".fbx");
    auto objOnly = c.filter("", "", "OnlyObj");
    ASSERT_EQ(objOnly.size(), 1u);
    EXPECT_EQ(fs::path(objOnly[0]->path).extension(), ".obj");
    fs::remove_all(root);
}

TEST(AssetCatalog, CategoriesFromSyntyPrefixes) {
    fs::path root = makeUserLayout();
    auto c = khy::AssetCatalog::scan(root.string());
    auto cats = c.categories();
    std::vector<std::string> expected = { "Characters", "Character parts", "Buildings", "Props", "Environment", "Vehicles", "Scenes" };
    EXPECT_EQ(cats, expected);
    auto chars = c.filter("", "Characters", "");
    ASSERT_EQ(chars.size(), 2u);
    EXPECT_TRUE(chars[0]->skinned);
    EXPECT_EQ(c.filter("POLYGON_Town", "Vehicles", "").size(), 1u);
    EXPECT_EQ(khy::categoryForAssetName("SM_Wep_Sword_01"), "Weapons");
    EXPECT_EQ(khy::categoryForAssetName("SM_Env_Rock_03"), "Environment");
    EXPECT_EQ(khy::categoryForAssetName("Banana"), "Other");
    fs::remove_all(root);
}

TEST(AssetCatalog, PicksMainTextureNotEmissionOrNormal) {
    fs::path root = makeUserLayout();
    auto c = khy::AssetCatalog::scan(root.string());
    EXPECT_EQ(fs::path(c.pack("POLYGON_Prototype")->defaultTexture).filename(), "PolygonPrototype_Texture_01.png");
    EXPECT_EQ(fs::path(c.pack("POLYGON_Town")->defaultTexture).filename(), "PolygonTown_Texture_01_A.png");
    // Variants and overlays: helpers (emission) excluded, grids separate.
    const khy::CatalogPack* proto = c.pack("POLYGON_Prototype");
    ASSERT_EQ(proto->textureVariants.size(), 2u);
    EXPECT_EQ(fs::path(proto->textureVariants[1]).filename(), "PolygonPrototype_Texture_02.png");
    ASSERT_EQ(proto->overlayTextures.size(), 1u);
    EXPECT_EQ(fs::path(proto->overlayTextures[0]).filename(), "PolygonPrototype_Texture_Grid_01.png");
    EXPECT_EQ(c.pack("POLYGON_Town")->textureDirs.size(), 1u);
    EXPECT_EQ(c.pack("nope"), nullptr);
    fs::remove_all(root);
}

TEST(AssetCatalog, SinglePackAsRootAndSourceFilesLayout) {
    fs::path root = khy_test::ownTemp("khy_catalog_single");
    fs::remove_all(root);
    touch(root / "_SourceFiles/Characters/SK_Guy_01.fbx");
    touch(root / "_SourceFiles/StaticMeshes/SM_Prop_Box_01.fbx");
    touch(root / "_SourceFiles/Textures/Pack_Texture_01.png");
    auto c = khy::AssetCatalog::scan(root.string());
    ASSERT_EQ(c.packs.size(), 1u);
    EXPECT_EQ(c.packs[0].name, "khy_catalog_single");
    EXPECT_EQ(c.assets.size(), 2u);
    EXPECT_FALSE(c.packs[0].defaultTexture.empty());
    fs::remove_all(root);
}

// Real packs Kees shared don't all say "_Texture_01": Pirates and the
// small packs use a bare "Texture_01", Nature "PolygonNature_01" next to
// ground/leaf detail textures, Pumpkin "POLYGON_Pumpkin_Tex". Maya's
// .mayaSwatches thumbnails are never the atlas.
TEST(AssetCatalog, FindsAtlasesWithoutTheUsualName) {
    fs::path root = khy_test::ownTemp("khy_catalog_names");
    fs::remove_all(root);
    touch(root / "Bare/SM_Prop_Bow_01.fbx");
    touch(root / "Bare/Texture_01.png");
    touch(root / "Nature/FBX/SM_Env_Tree_01.fbx");
    touch(root / "Nature/Textures/.mayaSwatches/PolygonNature_01.png");
    touch(root / "Nature/Textures/Ground_Textures/Mud.png");
    touch(root / "Nature/Textures/PolygonNature_01.png");
    touch(root / "Pumpkin/SM_Prop_Pumpkin_01.fbx");
    touch(root / "Pumpkin/POLYGON_Pumpkin_Tex.png");
    auto c = khy::AssetCatalog::scan(root.string());
    ASSERT_EQ(c.packs.size(), 3u);
    for (const auto& p : c.packs) {
        std::string t = fs::path(p.defaultTexture).filename().string();
        if (p.name == "Bare") {
            EXPECT_EQ(t, "Texture_01.png");
        }
        if (p.name == "Nature") {
            EXPECT_EQ(t, "PolygonNature_01.png");
            EXPECT_EQ(p.defaultTexture.find(".mayaSwatches"), std::string::npos);
        }
        if (p.name == "Pumpkin") {
            EXPECT_EQ(t, "POLYGON_Pumpkin_Tex.png");
        }
    }
    fs::remove_all(root);
}

TEST(AssetCatalog, SameNameInTwoPacksPrefersTheSceneOnes) {
    fs::path root = khy_test::ownTemp("khy_catalog_dupes");
    fs::remove_all(root);
    touch(root / "POLYGON_City/FBX/SM_Bld_Shop_01.fbx");
    touch(root / "PolygonTown_Source_Files/FBX/SM_Bld_Shop_01.fbx");
    khy::AssetCatalog c = khy::AssetCatalog::scan(root.string());
    const khy::CatalogAsset* town = c.find("SM_Bld_Shop_01", { "PolygonTown_Source_Files" });
    ASSERT_NE(town, nullptr);
    EXPECT_NE(town->path.find("PolygonTown"), std::string::npos);
    const khy::CatalogAsset* city = c.find("SM_Bld_Shop_01", { "POLYGON_City" });
    ASSERT_NE(city, nullptr);
    EXPECT_NE(city->path.find("POLYGON_City"), std::string::npos);
    EXPECT_NE(c.find("SM_Bld_Shop_01", { "Nope" }), nullptr); // any pack after that
    fs::remove_all(root);
}

TEST(AssetCatalog, TexturesNamedAfterTheAssetOrMaterial) {
    fs::path root = khy_test::ownTemp("khy_catalog_named");
    fs::remove_all(root);
    touch(root / "Town/FBX/SM_Env_Road_01.fbx");
    touch(root / "Town/FBX/SM_Bld_House_01.fbx");
    touch(root / "Town/Textures/PolygonTown_Texture_01_A.png");
    touch(root / "Town/Textures/PolygonTown_Road_01.png");
    touch(root / "Town/Textures/PolygonTown_Road_Normal.png");
    touch(root / "Nature/FBX/SM_Tree_Birch_01.fbx");
    touch(root / "Nature/FBX/SM_Tree_Pine_01.fbx");
    touch(root / "Nature/Textures/PolygonNature_01.png");
    touch(root / "Nature/Textures/Leaves/Leaves_Generic_Texture.png");
    touch(root / "Nature/Textures/Leaves/Leaves_Pine_Texture.png");
    touch(root / "Nature/Textures/Leaves/Leaves_Pine_MaskTexture.png");
    touch(root / "Nature/Textures/Trunks/Birch_Trunk_Texture.png");
    khy::AssetCatalog c = khy::AssetCatalog::scan(root.string());
    auto name = [](const std::string& p) { return fs::path(p).filename().string(); };
    EXPECT_EQ(name(c.namedTexture(*c.find("SM_Env_Road_01"))), "PolygonTown_Road_01.png");
    EXPECT_EQ(c.namedTexture(*c.find("SM_Bld_House_01")), "");
    EXPECT_EQ(name(c.namedTexture(*c.find("SM_Tree_Pine_01"), "Leave")), "Leaves_Pine_Texture.png");
    EXPECT_EQ(name(c.namedTexture(*c.find("SM_Tree_Birch_01"), "Leave")), "Leaves_Generic_Texture.png");
    EXPECT_EQ(name(c.namedTexture(*c.find("SM_Tree_Birch_01"), "Trunk")), "Birch_Trunk_Texture.png");
    EXPECT_EQ(c.namedTexture(*c.find("SM_Tree_Birch_01"), "lambert2"), "");
    fs::remove_all(root);
}

// Export thread 2026-11-25: POLYGON_Shops' Generic SM_Bld_Base_* walls name "PolygonShops_Walls_Texture_01.psd",
// which Synty never ships; the name lookup matched "texture" in Generic_Water_Texture.png and the walls were
// drawn with water. Now: the missing file's own prefix finds the pack atlas, and "texture" matches nothing.
TEST(AssetCatalog, AMissingSyntyTextureGetsItsPacksAtlasNotWater) {
    fs::path root = khy_test::ownTemp("khy_catalog_shops");
    fs::remove_all(root);
    touch(root / "POLYGON_Shops/Generic/FBX/SM_Bld_Base_Wall_01.fbx");
    touch(root / "POLYGON_Shops/Generic/Textures/Generic_Water_Texture.png");
    touch(root / "POLYGON_Shops/Generic/Textures/Generic_Grass_Texture.png");
    touch(root / "POLYGON_Shops/Shops/FBX/SM_Prop_Shelf_01.fbx");
    touch(root / "POLYGON_Shops/Shops/Textures/PolygonShops_Texture_01_B.png");
    touch(root / "POLYGON_Shops/Shops/Textures/PolygonShops_Texture_01_A.png");
    touch(root / "POLYGON_Shops/Shops/Textures/PolygonShops_Texture_02_A.png");
    khy::AssetCatalog c = khy::AssetCatalog::scan(root.string());
    auto name = [](const std::string& p) { return fs::path(p).filename().string(); };
    EXPECT_EQ(name(c.atlasFor("U:/Dropbox/SyntyStudios/PolygonShops/Textures/PolygonShops_Walls_Texture_01.psd")), "PolygonShops_Texture_01_A.png");
    EXPECT_EQ(c.atlasFor("Foo_Walls_Texture_01.psd"), "") << "a short prefix says nothing";
    EXPECT_EQ(c.atlasFor("PolygonDungeon_Texture_01.psd"), "") << "a pack that isn't here";
    const khy::CatalogAsset* wall = c.find("SM_Bld_Base_Wall_01");
    ASSERT_NE(wall, nullptr);
    const std::string named = c.namedTexture(*wall, "PolygonShops_Walls_Texture");
    EXPECT_EQ(named.find("Water"), std::string::npos) << named << ": 'texture' is in every name, it matches nothing";
    EXPECT_EQ(c.namedTexture(*wall, "Generic_Texture"), "");
    fs::remove_all(root);
}

TEST(AssetCatalog, MissingOrEmptyFolderIsEmptyNotAnError) {
    EXPECT_TRUE(khy::AssetCatalog::scan("/no/such/folder").packs.empty());
    fs::path root = khy_test::ownTemp("khy_catalog_empty");
    fs::remove_all(root);
    fs::create_directories(root / "Stuff");
    EXPECT_TRUE(khy::AssetCatalog::scan(root.string()).assets.empty());
    EXPECT_TRUE(khy::AssetCatalog::scan(root.string()).errors.empty());
    EXPECT_TRUE(khy::AssetCatalog::scan("/no/such/folder").errors.empty());
    fs::remove_all(root);
}

// A read that fails once on a network share (EIO) is retried, and the
// scan is exactly what it would have been without the hiccup.
TEST(AssetCatalog, TransientReadErrorsAreRetried) {
    fs::path root = makeUserLayout();
    const khy::AssetCatalog clean = khy::AssetCatalog::scan(root.string());
    khy::CatalogScanOptions o;
    o.firstRetryDelayMs = 1;
    int injected = 0;
    o.injectListingError = [&](const std::string& dir, int attempt) {
        if (attempt == 1 && fs::path(dir).filename() == "Textures") {
            ++injected;
            return std::make_error_code(std::errc::io_error);
        }
        return std::error_code{};
    };
    const khy::AssetCatalog c = khy::AssetCatalog::scan(root.string(), o);
    EXPECT_GE(injected, 2); // both packs' Textures folders
    EXPECT_TRUE(c.errors.empty());
    ASSERT_EQ(c.packs.size(), clean.packs.size());
    for (size_t i = 0; i < c.packs.size(); ++i) {
        EXPECT_EQ(c.packs[i].defaultTexture, clean.packs[i].defaultTexture) << c.packs[i].name;
        EXPECT_EQ(c.packs[i].textureVariants, clean.packs[i].textureVariants) << c.packs[i].name;
    }
    EXPECT_EQ(c.assets.size(), clean.assets.size());
    fs::remove_all(root);
}

// A folder that keeps failing is reported (path + reason) and the rest of
// the pack is still scanned, instead of the scan silently stopping there.
TEST(AssetCatalog, PersistentReadErrorIsReportedAndScanContinues) {
    fs::path root = makeUserLayout();
    khy::CatalogScanOptions o;
    o.attempts = 3;
    o.firstRetryDelayMs = 1;
    int tries = 0;
    o.injectListingError = [&](const std::string& dir, int) {
        if (fs::path(dir) == root / "POLYGON_Town" / "Textures") {
            ++tries;
            return std::make_error_code(std::errc::io_error);
        }
        return std::error_code{};
    };
    const khy::AssetCatalog c = khy::AssetCatalog::scan(root.string(), o);
    EXPECT_EQ(tries, 3);
    ASSERT_EQ(c.errors.size(), 1u);
    EXPECT_EQ(fs::path(c.errors[0].path), root / "POLYGON_Town" / "Textures");
    EXPECT_NE(c.errors[0].message.find("after 3 attempts"), std::string::npos) << c.errors[0].message;
    // Everything else is still there, including Town's models.
    EXPECT_NE(c.find("SM_Bld_House_01"), nullptr);
    EXPECT_NE(c.find("SK_Character_Father_01"), nullptr);
    ASSERT_NE(c.pack("POLYGON_Prototype"), nullptr);
    EXPECT_FALSE(c.pack("POLYGON_Prototype")->defaultTexture.empty());
    fs::remove_all(root);
}

// Errors that won't go away (permission denied, not found) aren't retried.
TEST(AssetCatalog, PermanentErrorsAreNotRetried) {
    fs::path root = makeUserLayout();
    khy::CatalogScanOptions o;
    o.firstRetryDelayMs = 1;
    int tries = 0;
    o.injectListingError = [&](const std::string& dir, int) {
        if (fs::path(dir).filename() != "OBJ") return std::error_code{};
        ++tries;
        return std::make_error_code(std::errc::permission_denied);
    };
    const khy::AssetCatalog c = khy::AssetCatalog::scan(root.string(), o);
    EXPECT_EQ(c.errors.size(), 2u); // Prototype/OBJ and Town/OBJ, once each
    EXPECT_EQ(tries, 2);
    EXPECT_EQ(c.find("SM_Prop_OnlyObj_01"), nullptr); // lived only in the unreadable folder
    fs::remove_all(root);
}

#if !defined(_WIN32)
// A link pointing nowhere is reported, not skipped as if it weren't there.
TEST(AssetCatalog, BrokenLinkIsReported) {
    fs::path root = makeUserLayout();
    fs::create_symlink(root / "gone.fbx", root / "POLYGON_Town/FBX/SM_Prop_Missing_01.fbx");
    const khy::AssetCatalog c = khy::AssetCatalog::scan(root.string());
    ASSERT_EQ(c.errors.size(), 1u);
    EXPECT_NE(c.errors[0].path.find("SM_Prop_Missing_01"), std::string::npos);
    EXPECT_NE(c.find("SM_Bld_House_01"), nullptr);
    fs::remove_all(root);
}
#endif

TEST(AssetCatalog, RealSyntyPackIfInstalled) {
    fs::path root = fs::path(KHY_SOURCE_DIR) / "assets/synty";
    if (!fs::exists(root)) GTEST_SKIP() << "no packs in assets/synty";
    auto c = khy::AssetCatalog::scan(root.string());
    ASSERT_FALSE(c.packs.empty());
    EXPECT_GT(c.assets.size(), 400u);
    EXPECT_FALSE(c.filter("", "Characters", "").empty());
    // Every pack that ships an image has a default texture. Packs with no
    // images at all (Quaternius' animals: material colours only) have none.
    for (const auto& p : c.packs) {
        bool hasImage = false;
        for (const auto& e : fs::recursive_directory_iterator(p.root, fs::directory_options::skip_permission_denied)) {
            std::string ext = e.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (ext == ".png" || ext == ".tga" || ext == ".jpg") { hasImage = true; break; }
        }
        EXPECT_EQ(p.defaultTexture.empty(), !hasImage) << p.name;
    }
}

TEST(AssetCatalog, FindAssetFolderSearchesEnvThenParents) {
    if (khy::cc0OnlyAssets()) GTEST_SKIP() << "a CC0-only build never looks in environment folders or packs (the AssetCc0 tests cover that)";
    fs::path base = khy_test::ownTemp("khy_find_root");
    // A name no real folder has: the search also walks up from the working
    // directory (bin/runtime/ in a build), five folders, which on a dev PC
    // reaches the folder the repository sits in, and a real assets/packs
    // there was found first (2026-11-13).
    const std::string kName = "assets/khy_find_root_packs";
    fs::remove_all(base);
    fs::create_directories(base / kName);
    fs::create_directories(base / "build/bin");
    std::vector<std::string> searched;
    // from the executable folder two levels down
    std::string found = khy::findAssetFolder(kName, {}, (base / "build/bin").string(), &searched);
    EXPECT_EQ(fs::path(found), fs::weakly_canonical(base / kName));
    EXPECT_FALSE(searched.empty());
    // env var wins
    fs::create_directories(base / "elsewhere");
    setEnv("KHY_TEST_ASSETS", (base / "elsewhere").string());
    EXPECT_EQ(fs::path(khy::findAssetFolder(kName, { "KHY_TEST_ASSETS" }, (base / "build/bin").string())),
              fs::weakly_canonical(base / "elsewhere"));
    setEnv("KHY_TEST_ASSETS", "");
    EXPECT_EQ(khy::findAssetFolder("definitely/not/here", {}, (base / "build/bin").string()), "");
    fs::remove_all(base);
}

// Task 138 (2026-11-13): from play/ and from the build, the nearest
// assets/animations is the game's own runtime/ copy with UAL1 only, and it
// hid UAL2.fbx and mixamo/ in khymera-engine/assets/animations above it, so
// vault, climb and hang used stand-in poses. The layout is Kees's PC: the
// repository checkout is khymera-engine/ itself, play/ and build-release/ inside it.
TEST(AssetCatalog, FindAssetFileSearchesEveryFolderUpTheTree) {
    if (khy::cc0OnlyAssets()) GTEST_SKIP() << "a CC0-only build never looks in environment folders or packs (the AssetCc0 tests cover that)";
    // Its own name per run: two test runs at once don't remove each other's.
    const fs::path base = khy_test::ownTemp("khy_find_file");
    const std::string kName = "assets/khy_find_file_anims"; // no real folder has it (see above)
    fs::remove_all(base);
    const fs::path shared = base / "khymera-engine" / kName;
    touch(shared / "UAL1_Standard.fbx");
    touch(shared / "UAL2.fbx");
    touch(shared / "UAL2_RM.fbx");
    touch(shared / "mixamo/Hanging Idle.fbx");
    touch(shared / "Universal Animation Library 2[Source]/Unity/Deep.fbx");
    const fs::path play = base / "khymera-engine/play/runtime";
    const fs::path build = base / "khymera-engine/build-release/bin/runtime";
    touch(play / kName / "UAL1_Standard.fbx");
    touch(build / kName / "UAL1_Standard.fbx");
    auto same = [](const std::string& got, const fs::path& want) { return fs::path(got) == fs::weakly_canonical(want); };

    for (const fs::path& exe : { play, build }) {
        SCOPED_TRACE(exe.string());
        EXPECT_TRUE(same(khy::findAssetFolder(kName, {}, exe.string()), exe / kName)) << "the nearest folder, as before";
        EXPECT_TRUE(same(khy::findAssetFile(kName, "UAL1_Standard.fbx", {}, exe.string()), exe / kName / "UAL1_Standard.fbx"))
            << "a file the nearest folder has comes from there";
        EXPECT_TRUE(same(khy::findAssetFile(kName, "UAL2.fbx", {}, exe.string()), shared / "UAL2.fbx"));
        EXPECT_TRUE(same(khy::findAssetFile(kName, "UAL2_RM.fbx", {}, exe.string()), shared / "UAL2_RM.fbx"));
        EXPECT_TRUE(same(khy::findAssetFile(kName, "mixamo", {}, exe.string()), shared / "mixamo")) << "a folder is found too";
        EXPECT_TRUE(same(khy::findAssetFile(kName, "Deep.fbx", {}, exe.string()),
                         shared / "Universal Animation Library 2[Source]/Unity/Deep.fbx"))
            << "inside a pack folder, up to three deep";
        EXPECT_EQ(khy::findAssetFile(kName, "nothing.fbx", {}, exe.string()), "");
        const std::vector<std::string> all = khy::findAssetFolders(kName, {}, exe.string());
        ASSERT_EQ(all.size(), 2u);
        EXPECT_TRUE(same(all[0], exe / kName));
        EXPECT_TRUE(same(all[1], shared));
    }

    // The environment variable comes first; a file it lacks is still found
    // further up instead of being given up on.
    const fs::path env = base / "elsewhere";
    touch(env / "UAL2.fbx");
    setEnv("KHY_TEST_FIND_FILE", env.string());
    EXPECT_TRUE(same(khy::findAssetFile(kName, "UAL2.fbx", { "KHY_TEST_FIND_FILE" }, play.string()), env / "UAL2.fbx"));
    EXPECT_TRUE(same(khy::findAssetFile(kName, "mixamo", { "KHY_TEST_FIND_FILE" }, play.string()), shared / "mixamo"));
    // findAssetFolder still stops at the first folder: one place looked at.
    std::vector<std::string> searched;
    EXPECT_TRUE(same(khy::findAssetFolder(kName, { "KHY_TEST_FIND_FILE" }, play.string(), &searched), env));
    EXPECT_EQ(searched.size(), 1u);
    setEnv("KHY_TEST_FIND_FILE", "");

    // Started from inside play/runtime (working directory = executable
    // folder): each folder is listed once, not once per walk.
    std::error_code ec;
    const fs::path before = fs::current_path(ec);
    fs::current_path(play, ec);
    ASSERT_FALSE(ec) << ec.message();
    const std::vector<std::string> once = khy::findAssetFolders(kName, {}, play.string());
    fs::current_path(before, ec);
    EXPECT_EQ(once.size(), 2u);
    fs::remove_all(base);
}

// findPackFile, the games' fallback for UAL2.fbx: a play/runtime/assets/synty
// with other packs must not hide the pack in khymera-engine/assets/synty (task 138).
TEST(AssetCatalog, FindPackFileLooksInEveryAssetFolderUpTheTree) {
    if (khy::cc0OnlyAssets()) GTEST_SKIP() << "a CC0-only build never looks in environment folders or packs (the AssetCc0 tests cover that)";
    const fs::path base = khy_test::ownTemp("khy_find_pack");
    fs::remove_all(base);
    const fs::path play = base / "khymera-engine/play/runtime";
    touch(play / "assets/synty/Some_Other_Pack/x.fbx");
    touch(base / "khymera-engine/assets/synty/KHY_Test_Find_Pack/Unity/Deep.fbx");
    // The machine's own asset folder would answer first: out of the way.
    const char* had = std::getenv("KHY_ASSETS_DIR");
    const std::string kept = had ? had : "";
    const char* hadSynty = std::getenv("KHY_SYNTY_DIR");
    const std::string keptSynty = hadSynty ? hadSynty : "";
    setEnv("KHY_ASSETS_DIR", "");
    setEnv("KHY_SYNTY_DIR", "");
    EXPECT_EQ(fs::path(khy::findPackFile("KHY Test Find Pack", "Deep.fbx", play.string())),
              fs::weakly_canonical(base / "khymera-engine/assets/synty/KHY_Test_Find_Pack/Unity/Deep.fbx"));
    EXPECT_EQ(khy::findPackFile("KHY Test Find Pack", "nothing.fbx", play.string()), "");
    setEnv("KHY_ASSETS_DIR", kept);
    setEnv("KHY_SYNTY_DIR", keptSynty);
    fs::remove_all(base);
}

// A game's own models/ folder (ScriptModule::catalog): one pack named
// "game", searched before the installed packs, no atlas guessed.
TEST(AssetCatalog, AddsAGamesOwnModelsFirst) {
    khy::AssetCatalog catalog = khy::AssetCatalog::scan(makeUserLayout().string());
    const size_t packsBefore = catalog.packs.size();
    ASSERT_NE(catalog.find("SM_Prop_Crate_01"), nullptr);
    const fs::path own = khy_test::ownTemp("khy_catalog_own");
    fs::remove_all(own);
    touch(own / "Fox.glb");
    touch(own / "props/SM_Prop_Crate_01.gltf"); // the game's own crate wins over the pack's
    touch(own / "props/textures/crate.png");
    touch(own / "readme.txt");
    EXPECT_EQ(catalog.addOwnModels(own.string()), 2u);
    ASSERT_EQ(catalog.packs.size(), packsBefore + 1);
    const khy::CatalogPack& pack = catalog.packs.front();
    EXPECT_EQ(pack.name, "game");
    EXPECT_TRUE(pack.own);
    EXPECT_TRUE(pack.defaultTexture.empty());
    ASSERT_EQ(pack.textureDirs.size(), 1u);
    const khy::CatalogAsset* crate = catalog.find("SM_Prop_Crate_01");
    ASSERT_NE(crate, nullptr);
    EXPECT_EQ(crate->pack, "game");
    EXPECT_EQ(fs::path(crate->path).extension(), ".gltf");
    ASSERT_NE(catalog.find("Fox"), nullptr);
    EXPECT_EQ(catalog.pack("game"), &catalog.packs.front());
    // A missing folder adds nothing.
    EXPECT_EQ(catalog.addOwnModels((own / "nope").string()), 0u);
    EXPECT_EQ(catalog.packs.size(), packsBefore + 1);
}

// The hand-written atlas-variant test (OPTIMIZATION.md #52) answers exactly as the regex it replaced.
TEST(AssetCatalog, TextureVariantNamesMatchTheOldRegex) {
    const std::regex old(R"((^|_)texture_\d+(_[a-z0-9]{1,3})?$)");
    const std::vector<std::string> names = {
        "polygontown_texture_01_a", "polygon_texture_01", "texture_01", "texture_", "texture_x", "mytexture_01",
        "polygon_texture_01_abcd", "polygon_texture_01_", "polygon_texture_12_b2", "polygon_texture_1_a_b", "a_texture_01_texture_02",
        "a_texture_01x", "texture_01_texture_02_a", "_texture_9", "texture_01_ab!", "x_texture_007_zz9", "texturetexture_01",
        "polygon_town_texture_01_a_normal", "texture_texture_3", "", "_", "texture_0_", "t_texture_00_0",
    };
    for (const std::string& n : names) EXPECT_EQ(khy::isTextureVariantName(n), std::regex_search(n, old)) << n;
    // And a few thousand made-up names from the pieces.
    const char* parts[] = { "texture_", "_", "0", "12", "a", "b2", "x", "texture" };
    uint32_t seed = 7;
    for (int i = 0; i < 5000; ++i) {
        std::string n;
        const int len = int(seed % 6);
        for (int k = 0; k < len; ++k) {
            seed = seed * 1664525u + 1013904223u;
            n += parts[(seed >> 16) % 8];
        }
        seed = seed * 1664525u + 1013904223u;
        EXPECT_EQ(khy::isTextureVariantName(n), std::regex_search(n, old)) << n;
    }
}

TEST(AssetCatalog, OnlyPrototypeGridsAreWorldOverlays) {
    // POLYGON_Particle_FX ships a butterfly flipbook named "..._Wings_Grid"
    // and sorts before POLYGON_Prototype: the sandbox took it as the world
    // overlay and tiled butterflies over everything.
    fs::path root = khy_test::ownTemp("khy_catalog_grids");
    fs::remove_all(root);
    touch(root / "POLYGON_Particle_FX/FX/SM_Wing_01.fbx");
    touch(root / "POLYGON_Particle_FX/Textures/PolygonParticles_Wings_Grid.png");
    touch(root / "POLYGON_Prototype/StaticMeshes/SM_Prop_Crate_01.fbx");
    touch(root / "POLYGON_Prototype/Textures/PolygonPrototype_Texture_Grid_01.png");
    touch(root / "POLYGON_Prototype/Textures/PolygonPrototype_Texture_Grid_Glass_01.png");
    auto c = khy::AssetCatalog::scan(root.string());
    ASSERT_NE(c.pack("POLYGON_Particle_FX"), nullptr);
    EXPECT_TRUE(c.pack("POLYGON_Particle_FX")->overlayTextures.empty());
    ASSERT_NE(c.pack("POLYGON_Prototype"), nullptr);
    EXPECT_EQ(c.pack("POLYGON_Prototype")->overlayTextures.size(), 2u);
    fs::remove_all(root);
}

TEST(AssetCatalog, PackSlashNamePicksOnePacksAssetWhenSeveralShareIt) {
    fs::path root = khy_test::ownTemp("khy_catalog_qualified");
    fs::remove_all(root);
    touch(root / "POLYGON_NatureBiomes_AlpineMountain/FBX/SM_Env_Rock_01.fbx");
    touch(root / "POLYGON_NatureBiomes_AridDesert_SourceFiles_v1/FBX/SM_Env_Rock_01.fbx");
    touch(root / "POLYGON_NatureBiomes_AridDesert_SourceFiles_v1/FBX/SM_Env_Cactus_01.fbx");
    auto c = khy::AssetCatalog::scan(root.string());
    ASSERT_EQ(c.packs.size(), 2u);
    const khy::CatalogAsset* desert = c.findQualified("POLYGON_NatureBiomes_AridDesert/SM_Env_Rock_01");
    ASSERT_NE(desert, nullptr);
    EXPECT_NE(desert->path.find("AridDesert"), std::string::npos);
    const khy::CatalogAsset* alpine = c.findQualified("POLYGON_NatureBiomes_AlpineMountain/SM_Env_Rock_01");
    ASSERT_NE(alpine, nullptr);
    EXPECT_NE(alpine->path.find("AlpineMountain"), std::string::npos);
    EXPECT_NE(c.findQualified("PolygonNatureBiomesAridDesert/SM_Env_Cactus_01"), nullptr) << "pack names match as everywhere else";
    EXPECT_EQ(c.findQualified("SM_Env_Cactus_01"), c.find("SM_Env_Cactus_01")) << "a plain name is any pack's";
    std::string why;
    EXPECT_EQ(c.findQualified("POLYGON_NatureBiomes_AlpineMountain/SM_Env_Cactus_01", &why), nullptr) << "not that pack's, even though another has it";
    EXPECT_NE(why.find("pack 'POLYGON_NatureBiomes_AlpineMountain' has no 'SM_Env_Cactus_01'"), std::string::npos) << why;
    why.clear();
    EXPECT_EQ(c.findQualified("models/door", &why), nullptr);
    EXPECT_TRUE(why.empty()) << "not a pack: maybe a file in the game's folder";
    EXPECT_EQ(c.findQualified("POLYGON_NatureBiomes_AridDesert/FBX/SM_Env_Rock_01"), nullptr);
    fs::remove_all(root);
}

// 218-28: a build folder on another disk finds the assets through KHY_ASSET_ROOT.
TEST(AssetCatalog, AssetRootFindsAssetsFromABuildOnAnotherDisk) {
    const fs::path base = khy_test::ownTemp("khy_test_asset_root");
    fs::remove_all(base);
    fs::create_directories(base / "repo/assets/khy_test_root_pack");
    fs::create_directories(base / "elsewhere/build/bin");
    const std::string exe = (base / "elsewhere/build/bin").string();
    setEnv("KHY_ASSET_ROOT", "");
    EXPECT_EQ(khy::findAssetFolder("assets/khy_test_root_pack", {}, exe), "") << "nothing to walk up to without the root";
    setEnv("KHY_ASSET_ROOT", (base / "repo").string());
    EXPECT_EQ(fs::path(khy::findAssetFolder("assets/khy_test_root_pack", {}, exe)), fs::weakly_canonical(base / "repo/assets/khy_test_root_pack"));
    setEnv("KHY_ASSET_ROOT", (base / "repo/assets").string()); // assets/ itself works too
    EXPECT_EQ(fs::path(khy::findAssetFolder("assets/khy_test_root_pack", {}, exe)), fs::weakly_canonical(base / "repo/assets/khy_test_root_pack"));
    setEnv("KHY_ASSET_ROOT", (base / "not-there").string());
    std::vector<std::string> searched;
    EXPECT_EQ(khy::findAssetFolder("assets/khy_test_root_pack", {}, exe, &searched), "");
    bool said = false;
    for (const std::string& s : searched) said = said || s.find("KHY_ASSET_ROOT: not a folder") != std::string::npos;
    EXPECT_TRUE(said) << "the places searched say the root is not a folder";
    setEnv("KHY_ASSET_ROOT", "");
    fs::remove_all(base);
}

// The b34 undo test: Showcase's C++ loads its plants from the shared pack copy, the project has its own (R7). Ctrl+D and
// Ctrl+C found no asset for them and did nothing. The same pack file in another copy now names the project's asset.
TEST(AssetCatalog, TheSamePackFileInAnotherCopyIsFound) {
    khy::CatalogAsset a;
    a.name = "SM_Plant_Bush_02";
    a.pack = "POLYGON_Nature";
    a.path = "/games/showcase/assets/synty/POLYGON_Nature/FBX/SM_Plant_Bush_02.fbx";
    EXPECT_TRUE(khy::samePackFile("/repo/assets/synty/POLYGON_Nature/FBX/SM_Plant_Bush_02.fbx", a));
    EXPECT_TRUE(khy::samePackFile("assets/synty/POLYGON_Nature/FBX/SM_Plant_Bush_02.fbx", a));
    // A pack folder as it was extracted ("..._SourceFiles_v2") is the same pack.
    EXPECT_TRUE(khy::samePackFile("/x/POLYGON_Nature_Source_Files_v2/FBX/SM_Plant_Bush_02.fbx", a));
    // The same name in another pack, or another folder of the pack, is another file.
    EXPECT_FALSE(khy::samePackFile("/repo/assets/synty/POLYGON_Town/FBX/SM_Plant_Bush_02.fbx", a));
    EXPECT_FALSE(khy::samePackFile("/repo/assets/synty/POLYGON_Nature/OBJ/SM_Plant_Bush_02.fbx", a));
    EXPECT_FALSE(khy::samePackFile("/repo/SM_Plant_Bush_02.fbx", a));
    EXPECT_FALSE(khy::samePackFile("", a));
}

// A CC0-only build never looks for licensed packs (task 58).
TEST(AssetCc0, LicensedFoldersAreNamedByTheirParts) {
    EXPECT_TRUE(khy::isPaidAssetPath("assets/synty"));
    EXPECT_TRUE(khy::isPaidAssetPath("/home/me/Synty/POLYGON_Town"));
    EXPECT_TRUE(khy::isPaidAssetPath("assets/unity-store"));
    EXPECT_TRUE(khy::isPaidAssetPath("assets/sprites"));
    EXPECT_TRUE(khy::isPaidAssetPath("assets/sounds"));
    EXPECT_TRUE(khy::isPaidAssetPath("assets/animations/mixamo"));
    EXPECT_TRUE(khy::isPaidAssetPath("assets\\animations\\synty"));
    EXPECT_FALSE(khy::isPaidAssetPath("assets/animations"));
    EXPECT_FALSE(khy::isPaidAssetPath("assets/prompts/xelu"));
    EXPECT_FALSE(khy::isPaidAssetPath("assets/ambience"));
    EXPECT_FALSE(khy::isPaidAssetPath("assets/fonts"));
    EXPECT_FALSE(khy::isPaidAssetPath("sprites")); // only assets/sprites is the pack folder
}

TEST(AssetCc0, ASettingPointingAtAPackIsIgnoredAndAFreeFileIsStillFound) {
    const fs::path root = khy_test::ownTemp("khy_cc0_root");
    fs::remove_all(root);
    touch(root / "assets/animations/mixamo/run.fbx");
    touch(root / "assets/animations/UAL1_Standard.fbx");
    touch(root / "mine/POLYGON_Town/FBX/a.fbx");
    const char* hadCc0 = std::getenv("KHY_ASSETS_CC0");
    const std::string oldCc0 = hadCc0 ? hadCc0 : "";
    const char* hadRoot = std::getenv("KHY_ASSET_ROOT");
    const std::string oldRoot = hadRoot ? hadRoot : "";
    setEnv("KHY_ASSET_ROOT", root.string());
    setEnv("KHY_SYNTY_DIR", (root / "mine").string());
#ifndef KHY_CC0_ONLY
    // Everything on this machine is found, as before.
    setEnv("KHY_ASSETS_CC0", "");
    EXPECT_FALSE(khy::cc0OnlyAssets());
    EXPECT_FALSE(khy::findAssetFile("assets/animations", "run.fbx", { "KHY_ANIMATIONS_DIR" }).empty());
    EXPECT_FALSE(khy::findAssetFolder("assets/synty", { "KHY_SYNTY_DIR" }).empty());
#endif
    setEnv("KHY_ASSETS_CC0", "1");
    EXPECT_TRUE(khy::cc0OnlyAssets());
    EXPECT_TRUE(khy::findAssetFile("assets/animations", "run.fbx", { "KHY_ANIMATIONS_DIR" }).empty()) << "Mixamo is not used";
    EXPECT_TRUE(khy::findAssetFile("assets/animations", "mixamo", { "KHY_ANIMATIONS_DIR" }).empty());
    EXPECT_FALSE(khy::findAssetFile("assets/animations", "UAL1_Standard.fbx", { "KHY_ANIMATIONS_DIR" }).empty()) << "the CC0 mannequin is";
    std::vector<std::string> searched;
    EXPECT_EQ(khy::findAssetFolder("assets/synty", { "KHY_SYNTY_DIR" }, {}, &searched), "") << "a setting cannot point at a pack";
    ASSERT_FALSE(searched.empty());
    EXPECT_NE(searched.back().find("CC0-only"), std::string::npos);
    EXPECT_EQ(khy::findAssetFolder("assets/sprites", { "KHY_SPRITES_DIR" }), "");
    setEnv("KHY_SYNTY_DIR", "");
    setEnv("KHY_ASSETS_CC0", oldCc0);
    setEnv("KHY_ASSET_ROOT", oldRoot);
    fs::remove_all(root);
}

TEST(AssetCc0, TheAssetRootIsTheEnvironmentsOrTheOneBakedIn) {
    const char* hadRoot = std::getenv("KHY_ASSET_ROOT");
    const std::string oldRoot = hadRoot ? hadRoot : "";
    setEnv("KHY_ASSET_ROOT", "/somewhere/else");
    ASSERT_NE(khy::assetRootSetting(), nullptr);
    EXPECT_STREQ(khy::assetRootSetting(), "/somewhere/else");
    setEnv("KHY_ASSET_ROOT", "");
#ifndef KHY_DEFAULT_ASSET_ROOT
    EXPECT_EQ(khy::assetRootSetting(), nullptr);
#else
    EXPECT_STREQ(khy::assetRootSetting(), KHY_DEFAULT_ASSET_ROOT);
#endif
    setEnv("KHY_ASSET_ROOT", oldRoot);
}
