// The package's art guard (tools/packaging/art_guard.sh, run by package.sh):
// kit tag files (task 171, docs/KITS.md) pass, real art is still refused.
// Before the fix the guard's '*polygon*' and '*/SourceFiles/*' rules stopped
// every package on runtime/assets/kits/POLYGON_Dungeon.kit.json.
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

const char* kKitHead = "{\n  \"format\": \"kke.kit\",\n  \"version\": 1,\n  \"pack\": \"POLYGON_Dungeon\",\n  \"pieces\": []\n}\n";

// Runs the guard on a stage folder: its exit code, and what it printed in *out.
int guard(const fs::path& stage, std::string* out) {
    const fs::path script = fs::path(KKE_SOURCE_DIR) / "tools/packaging/art_guard.sh";
    const fs::path log = stage.parent_path() / (stage.filename().string() + ".txt");
    const std::string cmd = "bash '" + script.string() + "' '" + stage.string() + "' > '" + log.string() + "' 2>&1";
    const int st = std::system(cmd.c_str());
    *out = slurp(log);
    return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

struct Stage {
    fs::path dir;
    explicit Stage(const char* name) {
        dir = fs::temp_directory_path() / ("kke_art_guard_" + std::to_string(getpid())) / name;
        fs::create_directories(dir);
        write(dir / "runtime/assets/kits/POLYGON_Dungeon.kit.json", kKitHead);
        write(dir / "runtime/assets/kits/POLYGON_City_SourceFiles.kit.json", kKitHead);
        write(dir / "runtime/assets/kits/Low_Poly_Medieval_Weapons.kit.json", kKitHead);
        write(dir / "runtime/assets/animations/UAL1_Standard.fbx", "Kaydara FBX Binary");
        write(dir / "runtime/assets/animations/UAL2_Starter.fbx", "Kaydara FBX Binary");
        write(dir / "runtime/assets/animations/UAL2_Starter_RM.fbx", "Kaydara FBX Binary");
        write(dir / "games/kke_demo", "program");
    }
};
} // namespace

TEST(ArtGuard, KitTagFilesPass) {
    if (!fs::exists(fs::path(KKE_SOURCE_DIR) / "tools/packaging/art_guard.sh")) GTEST_SKIP() << "no source tree";
    Stage s("clean");
    std::string out;
    EXPECT_EQ(guard(s.dir, &out), 0) << out;
    EXPECT_TRUE(out.empty()) << out;
    std::error_code ec;
    fs::remove_all(s.dir.parent_path(), ec);
}

TEST(ArtGuard, ManualPagesNamedAfterAPackPass) {
    if (!fs::exists(fs::path(KKE_SOURCE_DIR) / "tools/packaging/art_guard.sh")) GTEST_SKIP() << "no source tree";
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
    if (!fs::exists(fs::path(KKE_SOURCE_DIR) / "tools/packaging/art_guard.sh")) GTEST_SKIP() << "no source tree";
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
    if (!fs::exists(fs::path(KKE_SOURCE_DIR) / "tools/packaging/art_guard.sh")) GTEST_SKIP() << "no source tree";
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
    fs::remove_all(fs::temp_directory_path() / ("kke_art_guard_" + std::to_string(getpid())), ec);
}
#endif
