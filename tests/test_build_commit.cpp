// G650: which build a program is (khy/BuildCommit.h): the commit written at build time, and the build-stamp.txt that
// refresh-playable leaves next to a game in play-games, which must name the same commit.

#include "khy/BuildCommit.h"
#include "khy/DevTools.h"

#include "TestEnv.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>

namespace {

std::filesystem::path stampedGame(const std::string& name, const std::string& stamp) {
    const std::filesystem::path game = khy_test::ownTemp(name);
    std::filesystem::remove_all(game);
    std::filesystem::create_directories(game / "runtime");
    if (!stamp.empty()) std::ofstream(game / "build-stamp.txt") << stamp;
    return game;
}

} // namespace

TEST(BuildCommit, TheBuildKnowsItsCommit) {
    const std::string c = khy::buildCommit();
    EXPECT_FALSE(c.empty());
    EXPECT_TRUE(c == "unknown" || c.size() >= 7) << c;
}

TEST(BuildCommit, AStampNamingTheSameCommitIsNoMismatch) {
    const auto game = stampedGame("stamp_same", "3800c0f5b 2026-12-13T05:20:11+01:00\n");
    const khy::BuildStamp b = khy::readBuildStamp(game / "runtime/", "3800c0f5b1");
    EXPECT_EQ(b.stamp, "3800c0f5b");
    EXPECT_FALSE(b.mismatch);
    EXPECT_EQ(b.line(), "build 3800c0f5b1");
    EXPECT_FALSE(khy::readBuildStamp(game / "runtime", "3800c0f5b1+changes").mismatch) << "uncommitted edits on the same commit";
    EXPECT_FALSE(khy::readBuildStamp(game / "runtime", "3800c0f").mismatch) << "a shorter hash of the same commit";
}

TEST(BuildCommit, AStampNamingAnotherCommitIsAMismatchSaidOnScreen) {
    const auto game = stampedGame("stamp_other", "1e9120d5f 2026-12-12T22:00:00+01:00\n");
    const khy::BuildStamp b = khy::readBuildStamp(game / "runtime", "3800c0f5b1");
    EXPECT_TRUE(b.mismatch);
    EXPECT_NE(b.line().find("stamp says 1e9120d5f"), std::string::npos) << b.line();
    EXPECT_TRUE(khy::readBuildStamp(game / "runtime", "unknown").mismatch) << "a build that does not know its commit is no match";
}

TEST(BuildCommit, NoStampIsNoMismatch) {
    const auto game = stampedGame("stamp_none", "");
    const khy::BuildStamp b = khy::readBuildStamp(game / "runtime", "3800c0f5b1");
    EXPECT_TRUE(b.file.empty());
    EXPECT_FALSE(b.mismatch);
}

TEST(BuildCommit, OneProofRunListForTheIntroTheSpawnGuardAndTheBuildLine) {
    if (!khy::dev::kEnabled) GTEST_SKIP() << "a shipping build has no developer switches";
    for (const char* name : { "KHY_SCENARIO", "KHY_INPUT_PLAYBACK", "KHY_SHOTS", "KHY_QUIT_AT_FRAME", "KHY_SKIP_INTRO", "KHY_OPTION_PROOF" })
        if (khy::dev::flag(name)) GTEST_SKIP() << name << " is set for this test run";
    EXPECT_FALSE(khy::dev::proofRun());
    {
        khy_test::ScopedEnv tape("KHY_INPUT_PLAYBACK", "tape.txt");
        EXPECT_TRUE(khy::dev::proofRun()) << "an input tape is a test run";
    }
    {
        khy_test::ScopedEnv off("KHY_INPUT_PLAYBACK", "0");
        EXPECT_FALSE(khy::dev::proofRun()) << "0 is off";
    }
}

// G747 (G703): the editor's status bar shows the build line itself; while it does, the overlay stays off (it drew over the
// game's name), and it comes back one frame after the bar stops (F5 play in the whole window), at any frame rate.
TEST(BuildCommit, TheOverlayStaysOffWhileTheStatusBarShowsTheLine) {
    const int f = 500000; // a frame well past anything the other tests note
    EXPECT_FALSE(khy::buildStampShownInUi(f));
    khy::noteBuildStampShownInUi(f);
    EXPECT_TRUE(khy::buildStampShownInUi(f));
    EXPECT_TRUE(khy::buildStampShownInUi(f + 1)) << "the overlay drawn before the bar in the next frame";
    EXPECT_FALSE(khy::buildStampShownInUi(f + 2)) << "the bar stopped: the overlay is back";
    EXPECT_FALSE(khy::buildStampShownInUi(f - 1)) << "a frame from before the note does not count";
}
