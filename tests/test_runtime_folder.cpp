#include "TestEnv.h"
#include "khy/RuntimeFolder.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

// Programs find the shared files (shaders, assets, ui...) wherever they sit:
// in a build tree's bin/<kind>/ with the files in bin/runtime/, or next to
// the files in a flat download (khy/RuntimeFolder.h, docs/WHERE_IS_WHAT.md).

namespace fs = std::filesystem;

namespace {

// The tests read the build's shared files by relative path (shaders/,
// assets/), as the games do: khy_tests lives in bin/tests/, so it starts in
// bin/runtime/ like a game would, wherever it was started from. Only when
// the working directory has no compiled shaders, so `cd bin/runtime &&
// ../tests/khy_tests` and a flat download behave as before.
struct EnterRuntimeFolder : ::testing::Environment {
    void SetUp() override {
        if (khy::hasCompiledShaders(".")) return;
        if (const char* dir = khy::runtimeBasePath(); dir && khy::hasCompiledShaders(fs::path(reinterpret_cast<const char8_t*>(dir)))) {
            std::error_code ec;
            fs::current_path(fs::path(reinterpret_cast<const char8_t*>(dir)), ec);
        }
    }
};
[[maybe_unused]] ::testing::Environment* const g_enterRuntimeFolder = ::testing::AddGlobalTestEnvironment(new EnterRuntimeFolder);

struct TempTree {
    fs::path root;
    TempTree() {
        root = khy_test::tempRoot() / ("khy_runtime_folder_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) + "_" +
                                            ::testing::UnitTest::GetInstance()->current_test_info()->name());
        fs::remove_all(root);
        fs::create_directories(root);
    }
    ~TempTree() {
        std::error_code ec;
        fs::remove_all(root, ec);
    }
    void file(const fs::path& rel) {
        fs::create_directories((root / rel).parent_path());
        std::ofstream(root / rel) << "x";
    }
    std::string dir(const fs::path& rel) const { return ((root / rel).lexically_normal() / "").string(); }
};

} // namespace

TEST(RuntimeFolder, ProgramInAKindFolderUsesBinRuntime) {
    TempTree t;
    t.file("bin/runtime/shaders/cube.vert.spv");
    fs::create_directories(t.root / "bin/games");
    EXPECT_EQ(khy::runtimeFolderFor(t.dir("bin/games")), t.dir("bin/runtime"));
}

TEST(RuntimeFolder, FlatDownloadUsesTheProgramsOwnFolder) {
    TempTree t;
    t.file("khymera-engine/shaders/cube.vert.spv");
    EXPECT_EQ(khy::runtimeFolderFor(t.dir("khymera-engine")), t.dir("khymera-engine"));
}

TEST(RuntimeFolder, FlatDownloadsBenchmarkFolderUsesTheFolderAbove) {
    TempTree t;
    t.file("khymera-engine/shaders/cube.vert.spv");
    fs::create_directories(t.root / "khymera-engine/benchmark");
    EXPECT_EQ(khy::runtimeFolderFor(t.dir("khymera-engine/benchmark")), t.dir("khymera-engine"));
}

TEST(RuntimeFolder, ShaderSourcesAreNotTheRuntimeFolder) {
    // The repository's engine/shaders/ holds GLSL, no .spv (BUG-093).
    TempTree t;
    t.file("repo/shaders/cube.vert");
    EXPECT_FALSE(khy::hasCompiledShaders(t.root / "repo"));
    t.file("repo/shaders/cube.vert.spv");
    EXPECT_TRUE(khy::hasCompiledShaders(t.root / "repo"));
}

TEST(RuntimeFolder, NothingFoundKeepsTheProgramsFolder) {
    TempTree t;
    fs::create_directories(t.root / "lonely");
    EXPECT_EQ(khy::runtimeFolderFor(t.dir("lonely")), t.dir("lonely"));
    EXPECT_EQ(khy::runtimeFolderFor(""), "");
}

// Path settings are made absolute from the start folder before a program
// moves to its runtime folder; numbers, switches and the frame part of a
// "<frame>:<file>" setting stay as typed (review of task 104: anchoring
// KHY_NET_REPLAY=0 turned the replay on).
TEST(RuntimeFolder, RelativeSettingPathsAreAnchoredOnlyWhereTheyArePaths) {
    using khy::SettingPath;
#ifdef _WIN32
    const fs::path start = "C:/kees/khymera-engine/build/bin";
    const std::string elsewhere = "D:/data/packs";
#else
    const fs::path start = "/home/kees/khymera-engine/build/bin";
    const std::string elsewhere = "/data/packs";
#endif
    auto at = [&](const char* rel) { return (start / rel).lexically_normal().string(); };
    EXPECT_EQ(khy::anchorSettingPath("run.tape", SettingPath::Whole, start), at("run.tape"));
    EXPECT_EQ(khy::anchorSettingPath("../packs", SettingPath::Whole, start), at("../packs"));
    EXPECT_EQ(khy::anchorSettingPath(elsewhere, SettingPath::Whole, start), elsewhere);
    EXPECT_EQ(khy::anchorSettingPath("0", SettingPath::UnlessSwitch, start), "0");
    EXPECT_EQ(khy::anchorSettingPath("1", SettingPath::UnlessSwitch, start), "1");
    EXPECT_EQ(khy::anchorSettingPath("cache", SettingPath::UnlessSwitch, start), at("cache"));
    EXPECT_EQ(khy::anchorSettingPath("600:lod.txt", SettingPath::AfterFrameColon, start), "600:" + at("lod.txt"));
    EXPECT_EQ(khy::anchorSettingPath("600", SettingPath::AfterFrameColon, start), "600");
    EXPECT_EQ(khy::anchorSettingPath("120,pose.txt", SettingPath::AfterFrameComma, start), "120," + at("pose.txt"));
    EXPECT_EQ(khy::anchorSettingPath("trace.json:300@60", SettingPath::CaptureSuffix, start), at("trace.json") + ":300@60");
    EXPECT_EQ(khy::anchorSettingPath("trace.json", SettingPath::CaptureSuffix, start), at("trace.json"));
    EXPECT_EQ(khy::anchorSettingPath(elsewhere + ".json:60", SettingPath::CaptureSuffix, start), elsewhere + ".json:60");
}

// setEnvironment reaches std::getenv, which most settings are read with
// (SDL_setenv_unsafe alone does not on Windows), and keeps a value already
// set when told not to overwrite.
TEST(RuntimeFolder, SetEnvironmentIsSeenByGetenv) {
    khy::setEnvironment("KHY_TEST_RUNTIME_ENV", "first");
    ASSERT_NE(std::getenv("KHY_TEST_RUNTIME_ENV"), nullptr);
    EXPECT_STREQ(std::getenv("KHY_TEST_RUNTIME_ENV"), "first");
    khy::setEnvironment("KHY_TEST_RUNTIME_ENV", "second", false);
    EXPECT_STREQ(std::getenv("KHY_TEST_RUNTIME_ENV"), "first");
    khy::setEnvironment("KHY_TEST_RUNTIME_ENV", "third");
    EXPECT_STREQ(std::getenv("KHY_TEST_RUNTIME_ENV"), "third");
}

// A packaged game read its scripts from the build machine's source path when that folder was there, and on Windows every account may make
// folders in C:\\. Only the build's own .source-dir says that a program runs from its build tree.
TEST(RuntimeFolder, OnlyABuildTreeReadsTheSourceItWasBuiltFrom) {
    TempTree t;
    t.file("src/games/a_game/scripts/main.lua");
    t.file("src2/games/a_game/scripts/main.lua");
    t.file("build/bin/runtime/shaders/cube.vert.spv");
    const fs::path scripts = t.root / "src/games/a_game/scripts", bin = t.root / "build/bin";
    EXPECT_FALSE(khy::builtFromSource(bin, scripts)) << "a download has no .source-dir: the folder is there, and is not read";
    std::ofstream(bin / ".source-dir") << (t.root / "src").generic_string() << "\n";
    EXPECT_TRUE(khy::builtFromSource(bin, scripts));
    EXPECT_FALSE(khy::builtFromSource(bin, t.root / "src/games/gone/scripts")) << "not there: its own copy";
    EXPECT_FALSE(khy::builtFromSource(bin, t.root / "src2/games/a_game/scripts")) << "beside the source, not in it";
    EXPECT_FALSE(khy::builtFromSource(bin, t.root / "src/../src2/games/a_game/scripts"));
    std::ofstream(bin / ".source-dir") << "\n";
    EXPECT_FALSE(khy::builtFromSource(bin, scripts));
}

TEST(RuntimeFolder, TheDrivesOwnRootIsNotLookedIn) {
    const fs::path root = fs::temp_directory_path().root_path();
    const std::vector<fs::path> up = khy::foldersAbove(root / "one" / "two");
    ASSERT_EQ(up.size(), 2u);
    EXPECT_EQ(up[0], root / "one" / "two");
    EXPECT_EQ(up[1], root / "one");
    EXPECT_TRUE(khy::foldersAbove(root).empty());
}
