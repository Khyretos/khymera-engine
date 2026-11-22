// Importing a file into a game's assets/ folder (kke/AssetImport.h).
#include "kke/AssetImport.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;
using namespace kke::assetimport;

namespace {
fs::path scratch(const char* name) {
    const fs::path d = fs::temp_directory_path() / ("kke_import_" + std::string(name));
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}
void write(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}
} // namespace

TEST(AssetImport, KindsAndFolders) {
    EXPECT_EQ(kindOf("a/Knight.FBX"), Kind::Model);
    EXPECT_EQ(kindOf("rock.glb"), Kind::Model);
    EXPECT_EQ(kindOf("wood.PNG"), Kind::Texture);
    EXPECT_EQ(kindOf("step.ogg"), Kind::Sound);
    EXPECT_EQ(kindOf("notes.txt"), Kind::Other);
    EXPECT_EQ(folderFor(Kind::Model), fs::path("assets/models"));
    EXPECT_STREQ(kindName(Kind::Texture), "texture");
}

TEST(AssetImport, AnObjComesWithItsMaterialsAndImages) {
    const fs::path src = scratch("obj_src"), game = scratch("obj_game");
    write(src / "crate.obj", "mtllib crate.mtl\nv 0 0 0\n");
    write(src / "crate.mtl", "newmtl wood\nmap_Kd -s 1 1 1 tex/wood.png\nbump tex/wood_n.png\nmap_Ks ../outside.png\n");
    write(src / "tex/wood.png", "png");
    write(src / "tex/wood_n.png", "png");
    write(src / "../outside.png", "png"); // outside the model's folder: left alone
    const Plan p = plan(src / "crate.obj", game);
    ASSERT_TRUE(p.problem.empty()) << p.problem;
    EXPECT_EQ(p.target, game / "assets/models/crate.obj");
    ASSERT_EQ(p.copies.size(), 4u); // the obj, its mtl, two images
    std::string why;
    ASSERT_TRUE(run(p, &why)) << why;
    EXPECT_TRUE(fs::exists(game / "assets/models/crate.mtl"));
    EXPECT_TRUE(fs::exists(game / "assets/models/tex/wood.png"));
    EXPECT_TRUE(fs::exists(game / "assets/models/tex/wood_n.png"));
    EXPECT_FALSE(fs::exists(game / "assets/outside.png"));
    // Again: refused unless Replace, or under another name.
    EXPECT_FALSE(plan(src / "crate.obj", game).problem.empty());
    Options replace;
    replace.overwrite = true;
    EXPECT_TRUE(plan(src / "crate.obj", game, replace).replaces);
    Options renamed;
    renamed.name = "crate_2";
    EXPECT_EQ(plan(src / "crate.obj", game, renamed).target, game / "assets/models/crate_2.obj");
    renamed.name = "../x";
    EXPECT_FALSE(plan(src / "crate.obj", game, renamed).problem.empty());
}

TEST(AssetImport, AGltfComesWithItsBuffersAndATextureGoesToTextures) {
    const fs::path src = scratch("gltf_src"), game = scratch("gltf_game");
    write(src / "bot.gltf", R"({"buffers":[{"uri":"bot.bin"}],"images":[{"uri":"maps/bot.png"},{"uri":"data:image/png;base64,AAAA"}]})");
    write(src / "bot.bin", "bin");
    write(src / "maps/bot.png", "png");
    const auto c = companions(src / "bot.gltf");
    ASSERT_EQ(c.size(), 2u);
    EXPECT_EQ(c[0], fs::path("bot.bin"));
    EXPECT_EQ(c[1], fs::path("maps/bot.png"));
    write(src / "wood.jpg", "jpg");
    const Plan t = plan(src / "wood.jpg", game);
    EXPECT_EQ(t.target, game / "assets/textures/wood.jpg");
    EXPECT_EQ(t.copies.size(), 1u);
    EXPECT_FALSE(plan(src / "missing.fbx", game).problem.empty());
    write(src / "notes.txt", "hi");
    EXPECT_FALSE(plan(src / "notes.txt", game).problem.empty()); // not something the engine reads
}
