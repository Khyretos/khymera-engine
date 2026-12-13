#include "TestEnv.h"
#include "khy/AssetBundle.h"
#include "khy/CookedFile.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;
namespace bundle = khy::bundle;
namespace cooked = khy::cooked;

namespace {

struct Folder {
    fs::path root;
    explicit Folder(const char* name) : root(khy_test::tempRoot() / (std::string("khy_bundle_") + name)) {
        fs::remove_all(root);
        fs::create_directories(root);
    }
    ~Folder() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    void put(const std::string& rel, const std::string& text) const {
        fs::create_directories((root / rel).parent_path());
        std::ofstream(root / rel, std::ios::binary) << text;
    }
    std::string path(const std::string& rel) const { return (root / rel).string(); }
};

std::string text(const std::string& path) {
    std::vector<uint8_t> bytes;
    std::string why;
    if (!cooked::readAssetFile(path, bytes, &why)) return "error: " + why;
    return std::string(bytes.begin(), bytes.end());
}

std::string disk(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

} // namespace

TEST(AssetBundle, TakesArtAndSoundsNotScriptsOrData) {
    Folder f("takes");
    f.put("model/a.bin", "mesh");
    f.put("model/a.gltf", "{}");
    f.put("data/b.bin", "own data");
    for (const char* art : { "a.png", "a.FBX", "a.ogg", "a.wav", "a.hdr", "a.cube", "a.vrm", "a.kkhpack", "a.aseprite", "PolygonX_MaterialList.txt" })
        EXPECT_TRUE(bundle::takes(f.root / art)) << art;
    for (const char* other : { "a.lua", "a.json", "a.yaml", "a.rml", "a.txt", "a.spv", "a.ttf", "game" })
        EXPECT_FALSE(bundle::takes(f.root / other)) << other;
    EXPECT_TRUE(bundle::takes(f.root / "model/a.bin"));  // a .gltf's meshes
    EXPECT_FALSE(bundle::takes(f.root / "data/b.bin"));
}

TEST(AssetBundle, PackedFilesReadAsBeforeAndNothingStaysToCopy) {
    Folder f("pack");
    std::vector<uint8_t> already;
    ASSERT_TRUE(cooked::cook({ 's', 'y', 'n' }, already));
    f.put("assets/synty/Pack/tex.png", std::string(already.begin(), already.end()));
    f.put("assets/sounds/step.ogg", "a footstep");
    f.put("games/my_game/assets/Zoë's tile.png", "a tile");
    f.put("games/my_game/scripts/main.lua", "print(1)");
    f.put("assets/fonts/font.ttf", "a font");
    f.put("manual/picture.png", "a manual picture");
    f.put("assets/empty.png", "");

    bundle::Packed packed, checked;
    std::string why;
    ASSERT_TRUE(bundle::pack(f.root, packed, &why)) << why;
    EXPECT_EQ(packed.files, 3u);
    ASSERT_TRUE(bundle::verify(f.root, checked, &why)) << why;
    EXPECT_EQ(checked.files, 3u);

    // The names stay, empty; the words are nowhere in the folder as they were.
    for (const char* rel : { "assets/synty/Pack/tex.png", "assets/sounds/step.ogg", "games/my_game/assets/Zoë's tile.png" }) {
        EXPECT_TRUE(fs::is_regular_file(f.root / rel)) << rel;
        EXPECT_EQ(fs::file_size(f.root / rel), 0u) << rel;
        EXPECT_TRUE(bundle::contains(f.path(rel))) << rel;
        EXPECT_TRUE(cooked::isCookedFile(f.path(rel))) << rel; // never cached on the player's PC
    }
    EXPECT_EQ(disk(f.path("assets/fonts/font.ttf")), "a font");
    EXPECT_EQ(disk(f.path("manual/picture.png")), "a manual picture");
    EXPECT_EQ(disk(f.path("games/my_game/scripts/main.lua")), "print(1)");
    EXPECT_EQ(disk(f.path(bundle::kName)).find("a footstep"), std::string::npos);
    EXPECT_EQ(disk(f.path(bundle::kName)).find("a tile"), std::string::npos);

    EXPECT_EQ(text(f.path("assets/synty/Pack/tex.png")), "syn");
    EXPECT_EQ(text(f.path("assets/sounds/step.ogg")), "a footstep");
    EXPECT_EQ(text(f.path("games/my_game/assets/Zoë's tile.png")), "a tile");
    EXPECT_EQ(text(f.path("games/my_game/scripts/../assets/Zoë's tile.png")), "a tile");
    // A placeholder someone deleted is still in the bundle.
    fs::remove(f.root / "assets/sounds/step.ogg");
    EXPECT_EQ(text(f.path("assets/sounds/step.ogg")), "a footstep");
    EXPECT_FALSE(bundle::contains(f.path("assets/sounds/other.ogg")));
    EXPECT_FALSE(bundle::contains(f.path("assets/empty.png")));
    EXPECT_EQ(text(f.path("assets/empty.png")), "");

    EXPECT_FALSE(bundle::pack(f.root, packed, &why)); // one bundle a folder
}

TEST(AssetBundle, ADamagedBundleAndALooseFileAreRefused) {
    Folder f("damaged");
    f.put("assets/a.png", "picture");
    bundle::Packed packed;
    std::string why;
    ASSERT_TRUE(bundle::pack(f.root, packed, &why)) << why;
    f.put("assets/late.png", "added afterwards");
    EXPECT_FALSE(bundle::verify(f.root, packed, &why));
    EXPECT_NE(why.find("outside the bundle"), std::string::npos) << why;
    fs::remove(f.root / "assets/late.png");
    std::string bytes = disk(f.path(bundle::kName));
    bytes[30] = static_cast<char>(bytes[30] ^ 1); // inside the first entry
    f.put(bundle::kName, bytes);
    EXPECT_FALSE(bundle::verify(f.root, packed, &why));
}

TEST(AssetBundle, AFileCookedForAnotherBuildStopsThePack) {
    Folder f("other");
    std::vector<uint8_t> sealed;
    ASSERT_TRUE(cooked::cook({ 'x' }, sealed));
    sealed[8] ^= 1; // another bake's tag
    f.put("assets/a.png", "plain");
    f.put("assets/b.png", std::string(sealed.begin(), sealed.end()));
    bundle::Packed packed;
    std::string why;
    EXPECT_FALSE(bundle::pack(f.root, packed, &why));
    EXPECT_NE(why.find("assets/b.png"), std::string::npos) << why;
    EXPECT_EQ(disk(f.path("assets/a.png")), "plain"); // nothing changed
    EXPECT_FALSE(fs::exists(f.root / bundle::kName));
}
