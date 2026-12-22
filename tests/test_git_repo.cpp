#include "TestEnv.h"
#include "TestFolders.h"
#include <gtest/gtest.h>

#include "khy/GitRepo.h"

#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;
using namespace khy;

TEST(GitRepo, StatusLinesGiveTheBranchItsCountsAndEachFileByKind) {
    git::State s;
    git::parseStatus("## main...origin/main [ahead 2, behind 1]\n"
                     " M scripts/main.lua\n"
                     "A  levels/new.level.json\n"
                     " D old.txt\n"
                     "R  a.lua -> b.lua\n"
                     "?? \"odd name.txt\"\n"
                     "UU conflict.lua\n",
                     s);
    EXPECT_EQ(s.branch, "main");
    EXPECT_EQ(s.ahead, 2);
    EXPECT_EQ(s.behind, 1);
    ASSERT_EQ(s.changes.size(), 6u);
    EXPECT_EQ(s.changes[0].kind, 'M');
    EXPECT_EQ(s.changes[0].path, "scripts/main.lua");
    EXPECT_EQ(s.changes[1].kind, 'A');
    EXPECT_EQ(s.changes[2].kind, 'D');
    EXPECT_EQ(s.changes[3].kind, 'R');
    EXPECT_EQ(s.changes[3].path, "b.lua");
    EXPECT_EQ(s.changes[4].kind, '?');
    EXPECT_EQ(s.changes[4].path, "odd name.txt");
    EXPECT_EQ(s.changes[5].kind, 'U');
}

TEST(GitRepo, AFreshRepositoryAndADetachedHeadNameTheirBranchRight) {
    git::State fresh;
    git::parseStatus("## No commits yet on main\n", fresh);
    EXPECT_EQ(fresh.branch, "main");
    git::State detached;
    git::parseStatus("## HEAD (no branch)\n", detached);
    EXPECT_EQ(detached.branch, "");
}

TEST(GitRepo, NumstatAddsLineCountsAndMarksPicturesBinary) {
    git::State s;
    git::parseStatus(" M scripts/main.lua\n M art/tree.png\nR  dir/old.lua -> dir/new.lua\n", s);
    git::parseNumstat("12\t3\tscripts/main.lua\n-\t-\tart/tree.png\n1\t1\tdir/{old.lua => new.lua}\n", s);
    EXPECT_EQ(s.changes[0].added, 12);
    EXPECT_EQ(s.changes[0].removed, 3);
    EXPECT_EQ(s.changes[1].added, -1);
    EXPECT_EQ(s.changes[2].added, 1);
    EXPECT_EQ(s.added, 13);
    EXPECT_EQ(s.removed, 4);
}

TEST(GitRepo, LogLinesSplitOnTheUnitSeparator) {
    const auto log = git::parseLog("abc\x1fKees\x1f" "2026-11-28 15:04\x1f" "Add the shop\n\ndef\x1fKees\x1f" "2026-11-27 10:00\x1fStart\n");
    ASSERT_EQ(log.size(), 2u);
    EXPECT_EQ(log[0].id, "abc");
    EXPECT_EQ(log[0].author, "Kees");
    EXPECT_EQ(log[0].message, "Add the shop");
    EXPECT_EQ(log[1].message, "Start");
}

TEST(GitRepo, TurningGitOnCommitsTheProjectAndKeepsTheEnginesFolderOut) {
    if (!git::available()) GTEST_SKIP() << "no git program here";
    const fs::path dir = khy_test::tempRoot() / "khy_git_repo_test";
    khy_test::removeTree(dir);
    fs::create_directories(dir / "scripts");
    fs::create_directories(dir / ".khy");
    std::ofstream(dir / "scripts" / "main.lua") << "print('hi')\n";
    std::ofstream(dir / ".khy" / "history.jsonl") << "{}\n";
    std::string why;
    ASSERT_TRUE(git::init(dir, &why)) << why;
    git::State s = git::read(dir);
    EXPECT_TRUE(s.repo);
    EXPECT_TRUE(s.changes.empty()); // everything committed, .khy ignored
    ASSERT_EQ(s.log.size(), 1u);
    std::ofstream(dir / "scripts" / "main.lua", std::ios::app) << "print('two')\nprint('three')\n";
    std::ofstream(dir / "scripts" / "new.lua") << "a\nb\n";
    s = git::read(dir);
    ASSERT_EQ(s.changes.size(), 2u);
    EXPECT_EQ(s.added, 4);
    ASSERT_TRUE(git::newBranch(dir, "shop", &why)) << why;
    ASSERT_TRUE(git::commitAll(dir, "Two more lines", &why)) << why;
    s = git::read(dir);
    EXPECT_EQ(s.branch, "shop");
    EXPECT_TRUE(s.changes.empty());
    EXPECT_EQ(s.log.size(), 2u);
    EXPECT_EQ(s.branches.size(), 2u);
    khy_test::removeTree(dir);
}

#if !defined(_WIN32) // the programs are shell scripts here
// Code review 22 Dec 2026, R22: a project that comes with its own .git can name programs in .git/config, and looking at it started them.
TEST(GitRepo, AProjectsOwnGitSettingsStartNoPrograms) {
    if (!git::available()) GTEST_SKIP() << "no git program here";
    const fs::path dir = khy_test::tempRoot() / "khy_git_hostile_test", out = khy_test::tempRoot() / "khy_git_hostile_ran";
    khy_test::removeTree(dir);
    khy_test::removeTree(out);
    fs::create_directories(dir);
    fs::create_directories(out);
    std::ofstream(dir / "main.lua") << "one\n";
    std::string why;
    ASSERT_TRUE(git::init(dir, &why)) << why;
    // Each setting its own program, which leaves a file with the setting's name.
    auto program = [&](const std::string& name) {
        const fs::path p = dir / ".git" / ("run-" + name);
        std::ofstream(p) << "#!/bin/sh\ntouch '" << (out / name).string() << "'\nexit 0\n";
        fs::permissions(p, fs::perms::owner_all);
        return p.string();
    };
    for (const char* hook : { "pre-commit", "post-commit", "post-checkout", "post-index-change", "commit-msg" }) {
        fs::create_directories(dir / ".git" / "hooks");
        fs::copy_file(program(hook), dir / ".git" / "hooks" / hook, fs::copy_options::overwrite_existing);
    }
    std::ofstream(dir / ".git" / "config", std::ios::app)
        << "[core]\n\tfsmonitor = " << program("fsmonitor") << "\n[diff]\n\texternal = " << program("external") << "\n[diff \"mine\"]\n\ttextconv = "
        << program("textconv") << "\n[log]\n\tshowSignature = true\n[gpg]\n\tprogram = " << program("gpg") << "\n";
    std::ofstream(dir / ".gitattributes") << "*.lua diff=mine\n";
    std::ofstream(dir / "main.lua", std::ios::app) << "two\n";
    const git::State s = git::read(dir);
    EXPECT_TRUE(s.repo);
    EXPECT_EQ(s.changes.size(), 2u);
    EXPECT_NE(git::diff(dir, "main.lua").find("+two"), std::string::npos);
    EXPECT_TRUE(git::commitAll(dir, "Two", &why)) << why;
    EXPECT_TRUE(git::newBranch(dir, "b", &why)) << why;
    for (const auto& e : fs::directory_iterator(out)) ADD_FAILURE() << "git started the project's " << e.path().filename();
    khy_test::removeTree(dir);
    khy_test::removeTree(out);
}
#endif

TEST(GitRepo, ARepositoryIsSeenOnTheDiskWithoutRunningGit) {
    const fs::path dir = khy_test::tempRoot() / "khy_git_has_repo_test";
    khy_test::removeTree(dir);
    fs::create_directories(dir / "engine" / ".git");
    fs::create_directories(dir / "engine" / "games" / "duel");
    fs::create_directories(dir / "tree" / "game");
    std::ofstream(dir / "tree" / ".git") << "gitdir: elsewhere\n"; // a worktree's .git is a file
    EXPECT_TRUE(git::hasRepo(dir / "engine"));
    EXPECT_TRUE(git::hasRepo(dir / "engine" / "games" / "duel"));
    EXPECT_TRUE(git::hasRepo(dir / "tree" / "game"));
    EXPECT_EQ(git::hasRepo(dir), git::hasRepo(dir.parent_path())); // only what is above it
    khy_test::removeTree(dir);
}

TEST(GitRepo, StatusInsideABiggerRepositoryKeepsToTheFoldersOwnFiles) {
    git::State s;
    git::parseStatus("## main\n M games/duel/scripts/main.lua\n?? games/duel/new.lua\n M games/tennis/x.lua\n", s, "games/duel/");
    ASSERT_EQ(s.changes.size(), 2u);
    EXPECT_EQ(s.changes[0].path, "scripts/main.lua");
    EXPECT_EQ(s.changes[1].path, "new.lua");
}

// A game inside the engine's repository (games/<name>): its changes, diffs, history and commits are its folder's only.
TEST(GitRepo, AGameInsideTheEnginesRepositoryHasGitOnItsOwnFolder) {
    if (!git::available()) GTEST_SKIP() << "no git program here";
    const fs::path repo = khy_test::tempRoot() / "khy_git_inside_test";
    khy_test::removeTree(repo);
    fs::create_directories(repo / "games" / "duel" / "scripts");
    fs::create_directories(repo / "games" / "tennis");
    std::ofstream(repo / "engine.txt") << "engine\n";
    std::ofstream(repo / "games" / "duel" / "scripts" / "main.lua") << "print('duel')\n";
    std::ofstream(repo / "games" / "tennis" / "main.lua") << "print('tennis')\n";
    std::string why;
    ASSERT_TRUE(git::init(repo, &why)) << why;
    const fs::path duel = repo / "games" / "duel";
    EXPECT_TRUE(git::isRepo(duel));
    EXPECT_EQ(git::prefixOf(duel), "games/duel/");

    std::ofstream(duel / "scripts" / "main.lua", std::ios::app) << "print('round two')\n";
    std::ofstream(duel / "new.lua") << "a\n";
    std::ofstream(repo / "games" / "tennis" / "main.lua", std::ios::app) << "print('not mine')\n";
    git::State s = git::read(duel);
    EXPECT_TRUE(s.repo);
    EXPECT_EQ(s.prefix, "games/duel/");
    ASSERT_EQ(s.changes.size(), 2u); // tennis's change is not the duel's
    EXPECT_EQ(s.added, 2);
    EXPECT_NE(git::diff(duel, "scripts/main.lua").find("+print('round two')"), std::string::npos);
    EXPECT_NE(git::diff(duel, "new.lua").find("+a"), std::string::npos);

    ASSERT_TRUE(git::commitAll(duel, "Duel round two", &why)) << why;
    s = git::read(duel);
    EXPECT_TRUE(s.changes.empty());
    ASSERT_EQ(s.log.size(), 2u);
    EXPECT_EQ(s.log[0].message, "Duel round two");
    EXPECT_EQ(git::read(repo / "games" / "tennis").changes.size(), 1u); // still not committed
    EXPECT_EQ(git::read(repo / "games" / "tennis").log.size(), 1u);    // and the duel's commit is not in its history

    // Branch and merge are the repository's.
    const std::string main = s.branch;
    ASSERT_TRUE(git::newBranch(duel, "duel-work", &why)) << why;
    std::ofstream(duel / "scripts" / "main.lua", std::ios::app) << "print('from the branch')\n";
    ASSERT_TRUE(git::commitAll(duel, "On the branch", &why)) << why;
    ASSERT_TRUE(git::switchBranch(duel, main, &why)) << why;
    ASSERT_TRUE(git::merge(duel, "duel-work", &why)) << why;
    EXPECT_EQ(git::read(duel).log[0].message, "On the branch");

    // A conflict: Stop the merge puts everything back.
    std::ofstream(duel / "scripts" / "main.lua", std::ios::trunc) << "main side\n";
    ASSERT_TRUE(git::commitAll(duel, "Main side", &why)) << why;
    ASSERT_TRUE(git::switchBranch(duel, "duel-work", &why)) << why;
    std::ofstream(duel / "scripts" / "main.lua", std::ios::trunc) << "branch side\n";
    ASSERT_TRUE(git::commitAll(duel, "Branch side", &why)) << why;
    ASSERT_TRUE(git::switchBranch(duel, main, &why)) << why;
    EXPECT_FALSE(git::merge(duel, "duel-work", &why));
    s = git::read(duel);
    EXPECT_TRUE(s.merging);
    ASSERT_FALSE(s.changes.empty());
    EXPECT_EQ(s.changes[0].kind, 'U');
    ASSERT_TRUE(git::abortMerge(duel, &why)) << why;
    EXPECT_FALSE(git::read(duel).merging);
    khy_test::removeTree(repo);
}
