// Row 33 (tester usability log 19 Dec): which editor has a game open, so Projects > Open in editor asks before a
// second editor opens the same game (khy/EditorOpenLock.h).

#include "TestEnv.h"
#include "khy/EditorOpenLock.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

#ifndef _WIN32
#include <unistd.h>
#endif

namespace {
namespace fs = std::filesystem;
namespace lock = khy::editorlock;

void writePid(const fs::path& game, long pid) {
    fs::create_directories(lock::lockFile(game).parent_path());
    std::ofstream(lock::lockFile(game)) << "{\"pid\": " << pid << "}\n";
}
} // namespace

TEST(EditorOpenLock, ItsOwnClaimIsNotAnotherEditorAndGoesAtRelease) {
    const fs::path game = khy_test::ownTemp("khy_editor_lock_own");
    fs::remove_all(game);
    fs::create_directories(game);
    EXPECT_EQ(lock::heldBy(game), 0) << "no file: free";
    ASSERT_TRUE(lock::claim(game));
    EXPECT_TRUE(fs::exists(lock::lockFile(game)));
    EXPECT_EQ(lock::heldBy(game), 0) << "this process's own claim";
    EXPECT_TRUE(lock::processRuns(lock::ownProcess()));
    lock::release(game);
    EXPECT_FALSE(fs::exists(lock::lockFile(game)));
    fs::remove_all(game);
}

TEST(EditorOpenLock, AGoneEditorsFileIsFreeAndAnothersIsLeftAlone) {
    const fs::path game = khy_test::ownTemp("khy_editor_lock_other");
    fs::remove_all(game);
    writePid(game, 2147483000L); // no such process: a crashed editor's file
    EXPECT_EQ(lock::heldBy(game), 0);
    writePid(game, -5);
    EXPECT_EQ(lock::heldBy(game), 0) << "a damaged number counts as free";
#ifndef _WIN32
    const long parent = long(getppid()); // runs as long as this test does
    writePid(game, parent);
    EXPECT_EQ(lock::heldBy(game), parent);
    lock::release(game); // not ours: stays
    EXPECT_TRUE(fs::exists(lock::lockFile(game)));
#endif
    fs::remove_all(game);
}
