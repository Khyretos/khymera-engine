// Convert to Khymera (khy): the kke -> khy rule for old projects, the backup and the undo (khy/ProjectConvert.h).
#include "khy/ProjectConvert.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <iterator>
#include <random>
#include <string>

namespace fs = std::filesystem;
using namespace khy::project;

namespace {

std::string slurp(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

void put(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}

fs::path freshFolder() {
    const fs::path d = fs::temp_directory_path() / ("khy-convert-" + std::to_string(std::random_device{}()));
    fs::remove_all(d);
    fs::create_directories(d);
    return d;
}

} // namespace

TEST(ProjectConvert, SwapFollowsTheRenameRules) {
    EXPECT_EQ(swapOldEngineName("kke.spawn(\"box\")"), "khy.spawn(\"box\")");
    EXPECT_EQ(swapOldEngineName("local k = kke"), "local k = khy");
    EXPECT_EQ(swapOldEngineName("KKE_ART_KEY_FILE"), "KHY_ART_KEY_FILE");
    EXPECT_EQ(swapOldEngineName("-DKKE_X=1"), "-DKHY_X=1");
    EXPECT_EQ(swapOldEngineName("libkke_engine.so"), "libkhy_engine.so");
    EXPECT_EQ(swapOldEngineName("activeKke"), "activeKhy");
    EXPECT_EQ(swapOldEngineName("\"\\nkke ready\""), "\"\\nkhy ready\"");
    // Words that only contain the letters stay: Dutch words, names, upper-case words.
    EXPECT_EQ(swapOldEngineName("lekker, bakker, mikke89, BKKE"), "lekker, bakker, mikke89, BKKE");
    EXPECT_EQ(countOldEngineName("kke.a(); kke.b(); KKE_C; lekker"), 3);
    EXPECT_EQ(countOldEngineName("khy.a()"), 0);
}

TEST(ProjectConvert, ConvertsKeepsOriginalsAndUndoes) {
    const fs::path d = freshFolder();
    const std::string mainLua = "-- lekker spel\nkke.log('hi')\nlocal t = kke.time()\n";
    put(d / "game.json", "{ \"title\": \"Old\" }\n");
    put(d / "scripts" / "main.lua", mainLua);
    put(d / "scripts" / "kke_helpers.lua", "return { k = kke }\n");
    put(d / "data" / "settings.json", "{ \"KKE_VOLUME\": 3 }\n");
    put(d / "assets" / "pic.png", std::string("\x89PNG\0kke", 8)); // not text: left alone
    put(d / ".khy" / "history.jsonl", "kke stays in the history\n");

    const OldNames found = findOldEngineName(d);
    ASSERT_TRUE(found.any());
    EXPECT_EQ(found.hits, 4);
    ASSERT_EQ(found.files.size(), 3u);
    ASSERT_EQ(found.renames.size(), 1u);
    EXPECT_EQ(found.renames[0].first, "scripts/kke_helpers.lua");
    EXPECT_EQ(found.renames[0].second, "scripts/khy_helpers.lua");

    const ConvertResult r = convertOldEngineName(d);
    ASSERT_TRUE(r.ok) << r.error;
    EXPECT_EQ(slurp(d / "scripts" / "main.lua"), "-- lekker spel\nkhy.log('hi')\nlocal t = khy.time()\n");
    EXPECT_FALSE(fs::exists(d / "scripts" / "kke_helpers.lua"));
    EXPECT_EQ(slurp(d / "scripts" / "khy_helpers.lua"), "return { k = khy }\n");
    EXPECT_EQ(slurp(d / "data" / "settings.json"), "{ \"KHY_VOLUME\": 3 }\n");
    EXPECT_EQ(slurp(d / "assets" / "pic.png"), std::string("\x89PNG\0kke", 8));
    EXPECT_EQ(slurp(d / ".khy" / "history.jsonl"), "kke stays in the history\n");
    // The originals, under their old names.
    EXPECT_EQ(slurp(r.backup / "scripts" / "main.lua"), mainLua);
    EXPECT_TRUE(fs::exists(r.backup / "scripts" / "kke_helpers.lua"));
    EXPECT_FALSE(findOldEngineName(d).any());

    std::string why;
    ASSERT_TRUE(undoConvertOldEngineName(d, r, &why)) << why;
    EXPECT_EQ(slurp(d / "scripts" / "main.lua"), mainLua);
    EXPECT_EQ(slurp(d / "scripts" / "kke_helpers.lua"), "return { k = kke }\n");
    EXPECT_FALSE(fs::exists(d / "scripts" / "khy_helpers.lua"));
    EXPECT_EQ(slurp(d / "data" / "settings.json"), "{ \"KKE_VOLUME\": 3 }\n");
    fs::remove_all(d);
}

TEST(ProjectConvert, NothingToDoChangesNothing) {
    const fs::path d = freshFolder();
    put(d / "scripts" / "main.lua", "khy.log('new')\n");
    const ConvertResult r = convertOldEngineName(d);
    EXPECT_TRUE(r.ok);
    EXPECT_FALSE(r.changed.any());
    EXPECT_TRUE(r.backup.empty());
    EXPECT_FALSE(fs::exists(d / ".khy" / "before-khy"));
    fs::remove_all(d);
}
