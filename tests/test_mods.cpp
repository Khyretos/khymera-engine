// The game's packs (ENG-G14, kke/Mods.h): scan, choices, what mounts.

#include "kke/Mods.h"

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

namespace {

void write(const fs::path& p, const std::string& text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p) << text;
}

} // namespace

TEST(Mods, ScanChoicesAndPackFiles) {
    const fs::path dir = fs::temp_directory_path() / "kke_test_mods";
    fs::remove_all(dir);
    write(dir / "mods/a/pack.json", R"({"id":"a","title":"A","version":"1.0.0"})");
    write(dir / "mods/a/scripts/Extra.lua", "print('a')");
    write(dir / "mods/b/pack.json", R"({"id":"b","title":"B","version":"1.0.0","dependencies":["a >= 2.0"]})");
    write(dir / "mods/broken/pack.json", "{ not json");
    kke::Mods mods;
    mods.scan(dir);
    EXPECT_EQ(mods.found.size(), 2u);
    EXPECT_FALSE(mods.problems.empty()) << "the broken pack.json is reported, not fatal";
    EXPECT_TRUE(mods.mounted("a"));
    EXPECT_FALSE(mods.mounted("b"));
    EXPECT_NE(mods.whyNot("b").find("a"), std::string::npos) << mods.whyNot("b");
    EXPECT_EQ(mods.packFile("scripts/extra.lua"), dir / "mods/a/scripts/Extra.lua") << "any case";

    mods.list.setEnabled("a", false);
    mods.resolve();
    EXPECT_FALSE(mods.mounted("a"));
    EXPECT_TRUE(mods.packFile("scripts/extra.lua").empty());
    ASSERT_TRUE(mods.save());
    kke::Mods again;
    again.scan(dir);
    EXPECT_FALSE(again.mounted("a")) << "mods.json kept the choice";
    fs::remove_all(dir);
}
