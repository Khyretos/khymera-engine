// Lua's video.record writes only inside the game's folder or "user://" (this user's recordings folder), only a .webm
// (security, 2026-11-28: any absolute path let a script or a mod overwrite files anywhere).

#include "TestEnv.h"
#include "khy/modules/ScriptModule.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace fs = std::filesystem;

namespace {
struct Folders {
    fs::path base, project, recordings;
    Folders() {
        base = khy_test::tempRoot() / ("khy-video-path-" + std::to_string(::testing::UnitTest::GetInstance()->random_seed()));
        project = base / "game";
        recordings = base / "recordings";
        fs::create_directories(project);
        fs::create_directories(recordings);
    }
    ~Folders() {
        std::error_code ec;
        fs::remove_all(base, ec);
    }
};
} // namespace

TEST(VideoRecordPath, AFileInTheGamesFolderOrUserIsAllowed) {
    const Folders f;
    std::string why;
    const fs::path a = khy::videoRecordPath("clips/intro.webm", f.project.string(), f.recordings.string(), &why);
    EXPECT_EQ(a.filename(), "intro.webm") << why;
    EXPECT_EQ(a.parent_path().filename(), "clips");
    const fs::path b = khy::videoRecordPath("user://trailer.webm", f.project.string(), f.recordings.string(), &why);
    EXPECT_EQ(b, fs::weakly_canonical(f.recordings) / "trailer.webm") << why;
}

TEST(VideoRecordPath, EverythingElseIsRefusedWithAReason) {
    const Folders f;
    for (const std::string& bad : { std::string("/etc/passwd.webm"), (f.base / "x.webm").string(), std::string("../outside.webm"),
                                   std::string("clips/../../outside.webm"), std::string("user://../game/x.webm"), std::string("scripts/main.lua"),
                                   std::string("user://notes.txt"), std::string("") }) {
        std::string why;
        EXPECT_TRUE(khy::videoRecordPath(bad, f.project.string(), f.recordings.string(), &why).empty()) << bad;
        EXPECT_FALSE(why.empty()) << bad;
    }
    std::string why;
    EXPECT_TRUE(khy::videoRecordPath("a.webm", "", f.recordings.string(), &why).empty()) << "no game folder";
}

TEST(VideoRecordPath, ALinkInsideThatLeadsOutIsRefused) {
    const Folders f;
    std::error_code ec;
    fs::create_directory_symlink(f.base, f.project / "out", ec);
    if (ec) GTEST_SKIP() << "no symlinks here: " << ec.message();
    std::string why;
    EXPECT_TRUE(khy::videoRecordPath("out/x.webm", f.project.string(), f.recordings.string(), &why).empty());
}
