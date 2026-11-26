// Importing a file into a game's assets/ folder (kke/AssetImport.h).
#include "kke/AssetImport.h"
#include "kke/Video.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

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
    EXPECT_EQ(kindOf("notes.txt"), Kind::Text);
    EXPECT_EQ(kindOf("photo.webp"), Kind::Texture);
    EXPECT_EQ(kindOf("intro.mp4"), Kind::Video);
    EXPECT_EQ(kindOf("water.frag"), Kind::Shader);
    EXPECT_EQ(kindOf("Inter.woff2"), Kind::Font);
    EXPECT_EQ(kindOf("pack.zip"), Kind::Archive);
    EXPECT_EQ(kindOf("setup.exe"), Kind::Other);
    EXPECT_EQ(folderFor(Kind::Model), fs::path("assets/models"));
    EXPECT_EQ(folderFor(fs::path("README.md")), fs::path("docs"));
    EXPECT_EQ(folderFor(fs::path("enemy.lua")), fs::path("scripts"));
    EXPECT_EQ(folderFor(fs::path("Boss.cpp")), fs::path("src"));
    EXPECT_EQ(folderFor(fs::path("waves.yaml")), fs::path("assets/data"));
    EXPECT_EQ(folderFor(fs::path("player.gd")), fs::path("assets/text"));
    EXPECT_STREQ(kindName(Kind::Texture), "texture");
    EXPECT_TRUE(engineReads("rock.glb"));
    EXPECT_FALSE(engineReads("rock.dae")); // copied in, but nothing reads it (the support matrix says so)
    EXPECT_FALSE(engineReads("photo.webp")); // a .png is made from it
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
    write(src / "wood.jpg", std::string("\xFF\xD8\xFF\xE0jpg", 7)); // a JPEG's first bytes
    const Plan t = plan(src / "wood.jpg", game);
    EXPECT_EQ(t.target, game / "assets/textures/wood.jpg");
    EXPECT_EQ(t.copies.size(), 1u);
    EXPECT_FALSE(plan(src / "missing.fbx", game).problem.empty());
    write(src / "notes.txt", "hi");
    const Plan n = plan(src / "notes.txt", game); // text: copied into docs/, opens in the code editor
    EXPECT_TRUE(n.problem.empty()) << n.problem;
    EXPECT_EQ(n.target, game / "docs/notes.txt");
}

// b58 import sweep: a 21-byte text file named .png and a broken .fbx were "Imported" with no warning.
TEST(AssetImport, ABrokenFileIsRefusedAndSaysWhy) {
    const fs::path src = scratch("broken_src"), game = scratch("broken_game");
    write(src / "broken.png", "this is not a picture");
    write(src / "broken.fbx", "not a model at all");
    write(src / "empty.wav", "");
    write(src / "good.png", std::string("\x89PNG\r\n\x1a\n....", 12));
    write(src / "good.fbx", "; FBX 7.4.0 project file\nFBXHeaderExtension:  {\n}\n");
    for (const char* bad : { "broken.png", "broken.fbx", "empty.wav" }) {
        const Plan p = plan(src / bad, game);
        EXPECT_FALSE(p.problem.empty()) << bad;
        EXPECT_TRUE(p.copies.empty()) << bad;
    }
    EXPECT_NE(plan(src / "broken.png", game).problem.find("damaged"), std::string::npos);
    EXPECT_TRUE(plan(src / "good.png", game).problem.empty());
    EXPECT_TRUE(plan(src / "good.fbx", game).problem.empty());
}

// Kees 2026-11-26: "if you drag in .exe ... it will be copied, but it is not something that is supported yet".
TEST(AssetImport, AnyFileComesInAndSaysWhatTheEngineDoesWithIt) {
    const fs::path src = scratch("any_src"), game = scratch("any_game");
    write(src / "setup.exe", std::string("MZ\0\0\x90\0binary", 12));
    write(src / "level.blend", std::string("BLENDER-v300\0\0", 14));
    write(src / "trailer.mp4", std::string("\0\0\0\x18" "ftypmp42", 12));
    write(src / "plan.weird", "plain words, no zero byte\n");
    for (const char* f : { "setup.exe", "level.blend", "plan.weird" }) {
        const Plan p = plan(src / f, game);
        EXPECT_TRUE(p.problem.empty()) << f << ": " << p.problem;
        EXPECT_FALSE(p.note.empty()) << f;
        std::string why;
        EXPECT_TRUE(run(p, &why)) << f << ": " << why;
        EXPECT_TRUE(fs::exists(p.target)) << p.target;
    }
    EXPECT_EQ(plan(src / "setup.exe", game, { "setup_2", false }).target, game / "assets/other/setup_2.exe");
    EXPECT_NE(plan(src / "setup.exe", game, { "setup_2", false }).note.find("unsupported"), std::string::npos);
    EXPECT_EQ(kindOf(src / "plan.weird"), Kind::Text); // no extension anybody named, but its bytes are text
    // A video that is not AV1 WebM: FFmpeg would make it one; this one is no video at all, so with FFmpeg there it says
    // why and keeps the original, and without FFmpeg it is copied as it is.
    const Plan v = plan(src / "trailer.mp4", game);
    EXPECT_TRUE(v.problem.empty()) << v.problem;
    EXPECT_FALSE(v.note.empty());
    std::string why;
    if (kke::video::ffmpegProgram().empty()) {
        EXPECT_TRUE(v.webm.empty());
        EXPECT_TRUE(run(v, &why)) << why;
    } else {
        EXPECT_EQ(v.webm, game / "assets/videos/trailer.webm");
        EXPECT_FALSE(run(v, &why));
        EXPECT_NE(why.find("FFmpeg"), std::string::npos) << why;
        EXPECT_NE(why.find("original was copied"), std::string::npos) << why;
        EXPECT_FALSE(fs::exists(v.webm));
    }
    EXPECT_TRUE(fs::exists(game / "assets/videos/trailer.mp4"));
}

// A picture the engine doesn't draw itself comes in with a .png made from it, which is what the game uses.
TEST(AssetImport, APictureTheEngineDoesNotDrawGetsAPng) {
    const fs::path src = scratch("pnm_src"), game = scratch("pnm_game");
    std::string ppm = "P6\n2 2\n255\n";
    for (int i = 0; i < 4; ++i) ppm += std::string("\xff\x80\x00", 3); // four orange pixels
    write(src / "tiny.ppm", ppm);
    const Plan p = plan(src / "tiny.ppm", game);
    ASSERT_TRUE(p.problem.empty()) << p.problem;
    EXPECT_EQ(p.target, game / "assets/textures/tiny.png");
    std::string why;
    ASSERT_TRUE(run(p, &why)) << why;
    EXPECT_TRUE(fs::exists(game / "assets/textures/tiny.ppm"));
    std::ifstream png(game / "assets/textures/tiny.png", std::ios::binary);
    std::string head(8, '\0');
    png.read(head.data(), 8);
    EXPECT_EQ(head, std::string("\x89PNG\r\n\x1a\n", 8));
    write(src / "fake.webp", "not a webp at all");
    EXPECT_NE(plan(src / "fake.webp", game).problem.find("damaged"), std::string::npos);
}

namespace {
// A .zip with stored (not compressed) files, written by hand: local headers, then the central directory.
void writeZip(const fs::path& file, const std::vector<std::pair<std::string, std::string>>& entries) {
    auto crc32 = [](const std::string& d) {
        uint32_t c = 0xFFFFFFFFu;
        for (unsigned char b : d) {
            c ^= b;
            for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
        }
        return ~c;
    };
    std::string out, central;
    auto u16 = [](std::string& s, uint32_t v) { s += char(v & 0xFF); s += char((v >> 8) & 0xFF); };
    auto u32 = [&](std::string& s, uint32_t v) { u16(s, v & 0xFFFF); u16(s, v >> 16); };
    for (const auto& [name, data] : entries) {
        const uint32_t at = uint32_t(out.size()), crc = crc32(data);
        u32(out, 0x04034b50); u16(out, 20); u16(out, 0); u16(out, 0); u16(out, 0); u16(out, 0);
        u32(out, crc); u32(out, uint32_t(data.size())); u32(out, uint32_t(data.size())); u16(out, uint32_t(name.size())); u16(out, 0);
        out += name + data;
        u32(central, 0x02014b50); u16(central, 20); u16(central, 20); u16(central, 0); u16(central, 0); u16(central, 0); u16(central, 0);
        u32(central, crc); u32(central, uint32_t(data.size())); u32(central, uint32_t(data.size())); u16(central, uint32_t(name.size()));
        u16(central, 0); u16(central, 0); u16(central, 0); u16(central, 0); u32(central, 0); u32(central, at);
        central += name;
    }
    const uint32_t cdAt = uint32_t(out.size());
    out += central;
    u32(out, 0x06054b50); u16(out, 0); u16(out, 0); u16(out, uint32_t(entries.size())); u16(out, uint32_t(entries.size()));
    u32(out, uint32_t(central.size())); u32(out, cdAt); u16(out, 0);
    write(file, out);
}
} // namespace

TEST(AssetImport, AZipIsUnpackedIntoAssetsAndNeverOutsideIt) {
    const fs::path src = scratch("zip_src"), game = scratch("zip_game");
    writeZip(src / "pack.zip", { { "readme.txt", "hello" }, { "art/stone.txt", "grey" } });
    const Plan p = plan(src / "pack.zip", game);
    ASSERT_TRUE(p.problem.empty()) << p.problem;
    EXPECT_EQ(p.target, game / "assets/pack");
    EXPECT_EQ(p.zipFiles, 2u);
    EXPECT_EQ(p.zipBytes, 9u);
    uint64_t seen = 0;
    std::string why;
    ASSERT_TRUE(run(p, &why, [&](uint64_t done, uint64_t) { seen = done; return true; })) << why;
    EXPECT_EQ(seen, 9u);
    std::ifstream in(game / "assets/pack/art/stone.txt");
    std::string text;
    in >> text;
    EXPECT_EQ(text, "grey");
    EXPECT_FALSE(plan(src / "pack.zip", game).problem.empty()); // there now: Replace, or another name
    writeZip(src / "evil.zip", { { "../../escaped.txt", "x" } });
    EXPECT_FALSE(run(plan(src / "evil.zip", game), &why));
    EXPECT_FALSE(fs::exists(game / "escaped.txt"));
    EXPECT_FALSE(fs::exists(game.parent_path() / "escaped.txt"));
    write(src / "broken.zip", "PK but not really");
    EXPECT_FALSE(plan(src / "broken.zip", game).problem.empty());
}
