#include "kke/RuntimeFolder.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

// Programs find the shared files (shaders, assets, ui...) wherever they sit:
// in a build tree's bin/<kind>/ with the files in bin/runtime/, or next to
// the files in a flat download (kke/RuntimeFolder.h, docs/WHERE_IS_WHAT.md).

namespace fs = std::filesystem;

namespace {

// The tests read the build's shared files by relative path (shaders/,
// assets/), as the games do: kke_tests lives in bin/tests/, so it starts in
// bin/runtime/ like a game would, wherever it was started from. Only when
// the working directory has no compiled shaders, so `cd bin/runtime &&
// ../tests/kke_tests` and a flat download behave as before.
struct EnterRuntimeFolder : ::testing::Environment {
    void SetUp() override {
        if (kke::hasCompiledShaders(".")) return;
        if (const char* dir = kke::runtimeBasePath(); dir && kke::hasCompiledShaders(fs::path(reinterpret_cast<const char8_t*>(dir)))) {
            std::error_code ec;
            fs::current_path(fs::path(reinterpret_cast<const char8_t*>(dir)), ec);
        }
    }
};
[[maybe_unused]] ::testing::Environment* const g_enterRuntimeFolder = ::testing::AddGlobalTestEnvironment(new EnterRuntimeFolder);

struct TempTree {
    fs::path root;
    TempTree() {
        root = fs::temp_directory_path() / ("kke_runtime_folder_" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()) + "_" +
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
    EXPECT_EQ(kke::runtimeFolderFor(t.dir("bin/games")), t.dir("bin/runtime"));
}

TEST(RuntimeFolder, FlatDownloadUsesTheProgramsOwnFolder) {
    TempTree t;
    t.file("kk-engine/shaders/cube.vert.spv");
    EXPECT_EQ(kke::runtimeFolderFor(t.dir("kk-engine")), t.dir("kk-engine"));
}

TEST(RuntimeFolder, FlatDownloadsBenchmarkFolderUsesTheFolderAbove) {
    TempTree t;
    t.file("kk-engine/shaders/cube.vert.spv");
    fs::create_directories(t.root / "kk-engine/benchmark");
    EXPECT_EQ(kke::runtimeFolderFor(t.dir("kk-engine/benchmark")), t.dir("kk-engine"));
}

TEST(RuntimeFolder, ShaderSourcesAreNotTheRuntimeFolder) {
    // The repository's engine/shaders/ holds GLSL, no .spv (BUG-093).
    TempTree t;
    t.file("repo/shaders/cube.vert");
    EXPECT_FALSE(kke::hasCompiledShaders(t.root / "repo"));
    t.file("repo/shaders/cube.vert.spv");
    EXPECT_TRUE(kke::hasCompiledShaders(t.root / "repo"));
}

TEST(RuntimeFolder, NothingFoundKeepsTheProgramsFolder) {
    TempTree t;
    fs::create_directories(t.root / "lonely");
    EXPECT_EQ(kke::runtimeFolderFor(t.dir("lonely")), t.dir("lonely"));
    EXPECT_EQ(kke::runtimeFolderFor(""), "");
}

// Path settings are made absolute from the start folder before a program
// moves to its runtime folder; numbers, switches and the frame part of a
// "<frame>:<file>" setting stay as typed (review of task 104: anchoring
// KKE_NET_REPLAY=0 turned the replay on).
TEST(RuntimeFolder, RelativeSettingPathsAreAnchoredOnlyWhereTheyArePaths) {
    using kke::SettingPath;
#ifdef _WIN32
    const fs::path start = "C:/kees/kk-engine/build/bin";
    const std::string elsewhere = "D:/data/packs";
#else
    const fs::path start = "/home/kees/kk-engine/build/bin";
    const std::string elsewhere = "/data/packs";
#endif
    auto at = [&](const char* rel) { return (start / rel).lexically_normal().string(); };
    EXPECT_EQ(kke::anchorSettingPath("run.tape", SettingPath::Whole, start), at("run.tape"));
    EXPECT_EQ(kke::anchorSettingPath("../packs", SettingPath::Whole, start), at("../packs"));
    EXPECT_EQ(kke::anchorSettingPath(elsewhere, SettingPath::Whole, start), elsewhere);
    EXPECT_EQ(kke::anchorSettingPath("0", SettingPath::UnlessSwitch, start), "0");
    EXPECT_EQ(kke::anchorSettingPath("1", SettingPath::UnlessSwitch, start), "1");
    EXPECT_EQ(kke::anchorSettingPath("cache", SettingPath::UnlessSwitch, start), at("cache"));
    EXPECT_EQ(kke::anchorSettingPath("600:lod.txt", SettingPath::AfterFrameColon, start), "600:" + at("lod.txt"));
    EXPECT_EQ(kke::anchorSettingPath("600", SettingPath::AfterFrameColon, start), "600");
    EXPECT_EQ(kke::anchorSettingPath("120,pose.txt", SettingPath::AfterFrameComma, start), "120," + at("pose.txt"));
    EXPECT_EQ(kke::anchorSettingPath("trace.json:300@60", SettingPath::CaptureSuffix, start), at("trace.json") + ":300@60");
    EXPECT_EQ(kke::anchorSettingPath("trace.json", SettingPath::CaptureSuffix, start), at("trace.json"));
    EXPECT_EQ(kke::anchorSettingPath(elsewhere + ".json:60", SettingPath::CaptureSuffix, start), elsewhere + ".json:60");
}

// setEnvironment reaches std::getenv, which most settings are read with
// (SDL_setenv_unsafe alone does not on Windows), and keeps a value already
// set when told not to overwrite.
TEST(RuntimeFolder, SetEnvironmentIsSeenByGetenv) {
    kke::setEnvironment("KKE_TEST_RUNTIME_ENV", "first");
    ASSERT_NE(std::getenv("KKE_TEST_RUNTIME_ENV"), nullptr);
    EXPECT_STREQ(std::getenv("KKE_TEST_RUNTIME_ENV"), "first");
    kke::setEnvironment("KKE_TEST_RUNTIME_ENV", "second", false);
    EXPECT_STREQ(std::getenv("KKE_TEST_RUNTIME_ENV"), "first");
    kke::setEnvironment("KKE_TEST_RUNTIME_ENV", "third");
    EXPECT_STREQ(std::getenv("KKE_TEST_RUNTIME_ENV"), "third");
}
