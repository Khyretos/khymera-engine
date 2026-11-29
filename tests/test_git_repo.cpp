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
    const fs::path dir = fs::temp_directory_path() / "khy_git_repo_test";
    fs::remove_all(dir);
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
    fs::remove_all(dir);
}
