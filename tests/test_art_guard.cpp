// The package's art guard (tools/packaging/art_guard.sh, run by package.sh):
// kit tag files (task 171, docs/KITS.md) pass, real art is still refused.
// Before the fix the guard's '*polygon*' and '*/SourceFiles/*' rules stopped
// every package on runtime/assets/kits/POLYGON_Dungeon.kit.json.
#include "TestEnv.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <system_error>
#include <utility>
#if defined(__linux__) && !defined(__ANDROID__)
#include <sys/wait.h>
#include <unistd.h>
#endif

#if defined(__linux__) && !defined(__ANDROID__)
namespace {
namespace fs = std::filesystem;

void write(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

std::string slurp(const fs::path& p) {
    std::ifstream f(p);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

const char* kKitHead = "{\n  \"format\": \"khy.kit\",\n  \"version\": 1,\n  \"pack\": \"POLYGON_Dungeon\",\n  \"pieces\": []\n}\n";

// Runs the guard on a stage folder: its exit code, and what it printed in *out.
int guard(const fs::path& stage, std::string* out, const char* mode = "") {
    const fs::path script = fs::path(KHY_SOURCE_DIR) / "tools/packaging/art_guard.sh";
    const fs::path log = stage.parent_path() / (stage.filename().string() + ".txt");
    const std::string cmd = "bash '" + script.string() + "' '" + stage.string() + "' " + mode + " > '" + log.string() + "' 2>&1";
    const int st = std::system(cmd.c_str());
    *out = slurp(log);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

struct Stage {
    fs::path dir;
    explicit Stage(const char* name) {
        dir = khy_test::tempRoot() / ("khy_art_guard_" + std::to_string(getpid())) / name;
        fs::create_directories(dir);
        write(dir / "runtime/assets/kits/POLYGON_Dungeon.kit.json", kKitHead);
        write(dir / "runtime/assets/kits/POLYGON_City_SourceFiles.kit.json", kKitHead);
        write(dir / "runtime/assets/kits/Low_Poly_Medieval_Weapons.kit.json", kKitHead);
        write(dir / "runtime/assets/animations/UAL1_Standard.fbx", "Kaydara FBX Binary");
        write(dir / "runtime/assets/animations/UAL2_Starter_RM.fbx", "Kaydara FBX Binary");
        write(dir / "runtime/assets/bodies/ubc_female/Superhero_Female_FullBody.fbx", "Kaydara FBX Binary"); // CC0 (U1 r2)
        write(dir / "games/khy_demo", "program");
    }
};
} // namespace

TEST(ArtGuard, KitTagFilesPass) {
    if (!fs::exists(fs::path(KHY_SOURCE_DIR) / "tools/packaging/art_guard.sh")) GTEST_SKIP() << "no source tree";
    Stage s("clean");
    std::string out;
    EXPECT_EQ(guard(s.dir, &out), 0) << out;
    EXPECT_TRUE(out.empty()) << out;
    std::error_code ec;
    fs::remove_all(s.dir.parent_path(), ec);
}

TEST(ArtGuard, ManualPagesNamedAfterAPackPass) {
    if (!fs::exists(fs::path(KHY_SOURCE_DIR) / "tools/packaging/art_guard.sh")) GTEST_SKIP() << "no source tree";
    Stage s("manual");
    write(s.dir / "runtime/manual/lessons/assets/synty-material-names-pick-their-texture.html", "<html>a lesson</html>");
    write(s.dir / "runtime/manual/lessons/assets/polygon-city-notes.md", "# notes");
    std::string out;
    EXPECT_EQ(guard(s.dir, &out), 0) << out;
    // A mesh hidden in the manual is still refused, by its type.
    write(s.dir / "runtime/manual/synty-wall.fbx", "Kaydara FBX Binary");
    EXPECT_EQ(guard(s.dir, &out), 1) << out;
    std::error_code ec;
    fs::remove_all(s.dir.parent_path(), ec);
}

TEST(ArtGuard, NotesInTheInstallersPayloadPassButNotArt) {
    if (!fs::exists(fs::path(KHY_SOURCE_DIR) / "tools/packaging/art_guard.sh")) GTEST_SKIP() << "no source tree";
    Stage s("payload");
    write(s.dir / "install/docs/lessons/assets/synty-material-names-pick-their-texture.md", "# a lesson");
    write(s.dir / "install/games/chaos_buddies/docs/pack/POLYGON_Town.files.txt", "SM_Env_Wall_01.fbx\n");
    std::string out;
    EXPECT_EQ(guard(s.dir, &out), 0) << out;
    // A pack's model in a project of the payload is refused, as is a binary file wearing a note's name.
    write(s.dir / "install/games/showcase/assets/synty/POLYGON_Dungeon/FBX/SM_Prop_TorchStick_01.fbx", "Kaydara FBX Binary");
    write(s.dir / "install/docs/synty-texture.md", std::string("PNG\0\0\0", 6));
    EXPECT_EQ(guard(s.dir, &out), 1) << out;
    EXPECT_EQ(std::count(out.begin(), out.end(), '\n'), 2) << out;
    std::error_code ec;
    fs::remove_all(s.dir.parent_path(), ec);
}

TEST(ArtGuard, RealArtNextToTheKitsIsStillRefused) {
    if (!fs::exists(fs::path(KHY_SOURCE_DIR) / "tools/packaging/art_guard.sh")) GTEST_SKIP() << "no source tree";
    // Each of these alone must stop the package.
    const std::pair<const char*, const char*> leaks[] = {
        { "runtime/assets/synty/POLYGON_Dungeon/FBX/SM_Env_Wall_01.fbx", "Kaydara FBX Binary" },   // a real mesh path
        { "runtime/assets/kits/SM_Env_Wall_01.fbx", "Kaydara FBX Binary" },                        // a mesh in the kits folder
        { "runtime/assets/kits/POLYGON_Dungeon/SM_Env_Wall_01.kit.json", kKitHead },               // not directly in kits/
        { "runtime/assets/kits/POLYGON_Town.kit.json", "Kaydara FBX Binary" },                     // a mesh renamed .kit.json
        { "runtime/assets/POLYGON_City_SourceFiles/Textures/Road.png", "png" },                    // pack textures
        { "runtime/assets/sounds/door.wav", "RIFF" },                                              // raw sound-library file
    };
    int k = 0;
    for (const auto& [path, text] : leaks) {
        Stage s(("leak" + std::to_string(k++)).c_str());
        write(s.dir / path, text);
        std::string out;
        EXPECT_EQ(guard(s.dir, &out), 1) << path << ": " << out;
        EXPECT_NE(out.find(path), std::string::npos) << path << " not named: " << out;
        EXPECT_EQ(std::count(out.begin(), out.end(), '\n'), 1) << "only the planted file is named: " << out;
        EXPECT_EQ(out.find("POLYGON_Dungeon.kit.json"), std::string::npos) << "a real kit file was refused: " << out;
    }
    std::error_code ec;
    fs::remove_all(khy_test::tempRoot() / ("khy_art_guard_" + std::to_string(getpid())), ec);
}
// Impostor cards (khy_impostor, ./khy bake) are pictures of the packs' models: a private art package (--cooked) carries them
// as it carries the models, a public package refuses them (Kees, 8 Dec).
TEST(ArtGuard, ImpostorCardsPassOnlyInAPrivatePackage) {
    if (!fs::exists(fs::path(KHY_SOURCE_DIR) / "tools/packaging/art_guard.sh")) GTEST_SKIP() << "no source tree";
    Stage s("cards");
    const std::string base = "runtime/games/biomes/impostors/POLYGON_Nature__SM_Env_Tree_Pine_01";
    const std::string png("\x89PNG\r\n\x1a\n", 8);
    write(s.dir / (base + ".impostor.json"), "{\n \"kind\": \"khy.impostor\",\n \"version\": 1\n}\n");
    write(s.dir / (base + ".impostor.png"), png);
    write(s.dir / (base + ".impostor_normal.png"), png);
    std::string out;
    EXPECT_EQ(guard(s.dir, &out), 1) << "a public package took cards: " << out;
    EXPECT_EQ(std::count(out.begin(), out.end(), '\n'), 3) << out;
    EXPECT_EQ(guard(s.dir, &out, "private"), 0) << out;
    // Even a private package refuses a mesh among them, a json that is not a card, a file that is not a picture,
    // and a card that is not in a game's impostors folder.
    write(s.dir / "runtime/games/biomes/impostors/POLYGON_Wall.fbx", "Kaydara FBX Binary");
    write(s.dir / "runtime/games/biomes/impostors/POLYGON_Bad.impostor.json", "Kaydara FBX Binary");
    write(s.dir / "runtime/games/biomes/impostors/POLYGON_Bad.impostor.png", "Kaydara FBX Binary");
    write(s.dir / "runtime/games/biomes/POLYGON_Elsewhere.impostor.png", png);
    EXPECT_EQ(guard(s.dir, &out, "private"), 1) << out;
    EXPECT_EQ(std::count(out.begin(), out.end(), '\n'), 4) << out;
    std::error_code ec;
    fs::remove_all(s.dir.parent_path(), ec);
}

TEST(ArtGuard, TheApkPackerLetsCardsThroughOnlyForAPrivateBuild) {
    const fs::path script = fs::path(KHY_SOURCE_DIR) / "build-setup/android/build_apk.py";
    if (!fs::exists(script)) GTEST_SKIP() << "no source tree";
    const std::string py =
        "import importlib.util as u,sys\n"
        "sp=u.spec_from_file_location('ba','" + script.string() + "');m=u.module_from_spec(sp);sp.loader.exec_module(m)\n"
        "c='games/biomes/impostors/POLYGON_Nature__SM_Env_Tree_Pine_01.impostor.png'\n"
        "ok=[m.looks_like_paid_art(c), not m.looks_like_paid_art(c,private=True),\n"
        " not m.looks_like_paid_art(c.replace('.png','.json'),True),\n"
        " not m.looks_like_paid_art('games/biomes/impostors/POLYGON_X.impostor_normal.png',True),\n"
        " m.looks_like_paid_art('games/biomes/impostors/POLYGON_X.fbx',True),\n"
        " m.looks_like_paid_art('games/biomes/POLYGON_X.impostor.png',True),\n"
        " m.looks_like_paid_art('assets/synty/POLYGON_X/Textures/a.png',True),\n"
        " not m.looks_like_paid_art('assets/animals/quaternius/Cow.fbx'),\n"
        " m.looks_like_paid_art('assets/animals/other/Cow.fbx',True)]\n"
        "sys.exit(0 if all(ok) else 1+ok.index(False))\n";
    const fs::path file = khy_test::tempRoot() / ("khy_apk_cards_" + std::to_string(getpid()) + ".py");
    write(file, py);
    const int st = std::system(("python3 -I '" + file.string() + "' > /dev/null 2>&1").c_str());
    std::error_code ec;
    fs::remove(file, ec);
    EXPECT_EQ(WIFEXITED(st) ? WEXITSTATUS(st) : -1, 0) << "exit code = the number of the first failing check";
}

// Row 87 round 3: aapt2 leaves a dot-name out of an APK (games/chaos_buddies/.khy/project.json: the baked lightmap's copy
// ids come from it), and a folder starting with "_": the packer sets those aside and adds them itself.
TEST(ArtGuard, TheApkPackerKeepsNamesAapt2WouldDrop) {
    const fs::path script = fs::path(KHY_SOURCE_DIR) / "build-setup/android/build_apk.py";
    if (!fs::exists(script)) GTEST_SKIP() << "no source tree";
    const fs::path work = khy_test::tempRoot() / ("khy_apk_names_" + std::to_string(getpid()));
    fs::remove_all(work);
    write(work / "assets/games/cb/.khy/project.json", "{}");
    write(work / "assets/games/cb/_old/a.txt", "a");
    write(work / "assets/games/cb/lightmaps/level.png", "p");
    write(work / "assets/games/cb/_keep.txt", "k");
    const std::string py =
        "import importlib.util as u,sys,pathlib\n"
        "sp=u.spec_from_file_location('ba','" + script.string() + "');m=u.module_from_spec(sp);sp.loader.exec_module(m)\n"
        "w=pathlib.Path('" + work.string() + "')\n"
        "moved=sorted(n for _,n in m.set_aside_named(w/'assets', w/'named'))\n"
        "ok=[moved==['assets/games/cb/.khy/project.json','assets/games/cb/_old/a.txt'],\n"
        " (w/'named/games/cb/.khy/project.json').is_file(), (w/'assets/games/cb/lightmaps/level.png').is_file(),\n"
        " not m.aapt2_drops('games/cb/_keep.txt'), m.aapt2_drops('games/cb/.khy/project.json')]\n"
        "sys.exit(0 if all(ok) else 1+ok.index(False))\n";
    const fs::path file = work / "check.py";
    write(file, py);
    const int st = std::system(("python3 -I '" + file.string() + "' > /dev/null 2>&1").c_str());
    std::error_code ec;
    fs::remove_all(work, ec);
    EXPECT_EQ(WIFEXITED(st) ? WEXITSTATUS(st) : -1, 0) << "exit code = the number of the first failing check";
}

// package.sh --private (an internal desktop package made without --cooked) is a known argument; one that is not stays refused.
TEST(ArtGuard, PackageShTakesThePrivateFlag) {
    const fs::path script = fs::path(KHY_SOURCE_DIR) / "tools/packaging/package.sh";
    if (!fs::exists(script)) GTEST_SKIP() << "no source tree";
    const fs::path log = khy_test::tempRoot() / ("khy_pkg_private_" + std::to_string(getpid()) + ".txt");
    // Both calls lack the required arguments, so the script must refuse them with exit code 1 (G502: the result is used).
    auto run = [&](const char* args) {
        const int st = std::system(("bash '" + script.string() + "' " + args + " > '" + log.string() + "' 2>&1").c_str());
        EXPECT_EQ(WIFEXITED(st) ? WEXITSTATUS(st) : -1, 1) << "package.sh " << args;
        return slurp(log);
    };
    const std::string known = run("--private");
    EXPECT_NE(known.find("--bin, --platform, --version and --out are required"), std::string::npos) << known;
    EXPECT_EQ(known.find("unknown argument"), std::string::npos) << known;
    EXPECT_NE(run("--privat").find("unknown argument '--privat'"), std::string::npos);
    std::error_code ec;
    fs::remove(log, ec);
}

// A rebake with new card names must not leave the old cards in the build folder (they were packaged).
TEST(ArtGuard, PruneRemovesCardsTheSourceNoLongerHas) {
    const fs::path script = fs::path(KHY_SOURCE_DIR) / "tools/packaging/prune_cards.cmake";
    if (!fs::exists(script) || std::system("cmake --version > /dev/null 2>&1") != 0) GTEST_SKIP() << "no source tree or no cmake";
    const fs::path root = khy_test::tempRoot() / ("khy_prune_" + std::to_string(getpid()));
    write(root / "src/POLYGON_A__SM_Tree.impostor.json", "{}");
    write(root / "dst/POLYGON_A__SM_Tree.impostor.json", "{}");
    write(root / "dst/SM_Tree.impostor.json", "{}"); // another pack's, from an older bake
    write(root / "dst/SM_Tree.impostor.png", "x");
    const int rc = std::system(("cmake -DSRC='" + (root / "src").string() + "' -DDEST='" + (root / "dst").string() + "' -P '" + script.string() +
                                "' > /dev/null 2>&1").c_str());
    EXPECT_EQ(rc, 0);
    EXPECT_TRUE(fs::exists(root / "dst/POLYGON_A__SM_Tree.impostor.json"));
    EXPECT_FALSE(fs::exists(root / "dst/SM_Tree.impostor.json"));
    EXPECT_FALSE(fs::exists(root / "dst/SM_Tree.impostor.png"));
    std::error_code ec;
    fs::remove_all(root, ec);
}
#endif
