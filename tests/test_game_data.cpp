// Game data files (khy/GameData.h) and data.* for Lua (khy/ScriptGameData.h): load, save, list, live updates in place.

#include "TestEnv.h"
#include "khy/GameData.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#if KHY_ENABLE_LUA
#include "khy/ScriptGameData.h"
#include "khy/ScriptVM.h"
#endif

using namespace khy;
namespace fs = std::filesystem;

namespace {
fs::path freshGame(const char* name) {
    const fs::path dir = khy_test::tempRoot() /
                         (std::string(name) + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir / "data" / "kd");
    return dir;
}
void write(const fs::path& file, const std::string& text) {
    std::ofstream(file) << text;
}
// A write the file watch must see even on a coarse clock: the file's time moved on by a second.
void writeLater(const fs::path& file, const std::string& text) {
    const auto was = fs::last_write_time(file);
    write(file, text);
    fs::last_write_time(file, was + std::chrono::seconds(1));
}
} // namespace

TEST(GameData, NamesAreLettersDigitsAndParts) {
    EXPECT_TRUE(GameData::validName("balance"));
    EXPECT_TRUE(GameData::validName("kd/tools-2_b"));
    for (const char* bad : { "", "../x", "a//b", "/a", "a/", "a.json", "a b", ".." }) EXPECT_FALSE(GameData::validName(bad)) << bad;
}

TEST(GameData, LoadListSaveAndSeeChanges) {
    const fs::path game = freshGame("khy_gamedata_");
    write(game / "data" / "balance.json", R"({ "tools": [ { "id": "claw", "price": 12 } ] })");
    write(game / "data" / "kd" / "town.yml", "streets: 3\n");
    write(game / "data" / "balance.schema.json", "{}");
    fs::create_directories(game / "data" / ".hidden");
    write(game / "data" / ".hidden" / "x.json", "{}");
    GameData store;
    store.setFolder(game);
    EXPECT_EQ(store.list(), (std::vector<std::string>{ "balance", "kd/town" }));
    nlohmann::json j;
    ASSERT_TRUE(store.load("balance", j));
    EXPECT_EQ(j["tools"][0]["price"], 12);
    ASSERT_TRUE(store.load("kd/town", j));
    EXPECT_EQ(j["streets"], 3);
    std::string why;
    EXPECT_FALSE(store.load("nothing", j, &why));
    EXPECT_NE(why.find("no data/nothing"), std::string::npos) << why;
    EXPECT_TRUE(store.changed().empty()) << "nothing written since the loads";

    // The game's own save is not reported back; an edit on disk is.
    ASSERT_TRUE(store.save("balance", nlohmann::json{ { "tools", nlohmann::json::array() } }));
    EXPECT_TRUE(store.changed().empty());
    writeLater(game / "data" / "balance.json", R"({ "tools": [] , "extra": 1 })");
    EXPECT_EQ(store.changed(), std::vector<std::string>{ "balance" });
    EXPECT_TRUE(store.changed().empty()) << "seen once";

    // The editor's set() writes one value and is seen as a change.
    ASSERT_TRUE(store.set("kd/town", "/streets", 5, &why)) << why;
    fs::last_write_time(store.fileOf("kd/town"), fs::last_write_time(store.fileOf("kd/town")) + std::chrono::seconds(1));
    EXPECT_EQ(store.changed(), std::vector<std::string>{ "kd/town" });
    ASSERT_TRUE(store.load("kd/town", j));
    EXPECT_EQ(j["streets"], 5);
    EXPECT_EQ(store.fileOf("kd/town").extension(), ".yml") << "kept in its own format";
}

#if KHY_ENABLE_LUA
TEST(GameData, LuaTablesStayTheSameTablesWhenTheFileChanges) {
    const fs::path game = freshGame("khy_gamedata_lua_");
    const fs::path file = game / "data" / "balance.json";
    write(file, R"({ "cart": { "spot": { "x": 1, "y": 2, "z": 3 }, "slow": 0.8 },
                     "tools": [ { "id": "claw", "price": 12 }, { "id": "sledge", "price": 40 } ], "gone": true })");
    GameData store;
    store.setFolder(game);
    ScriptVM vm;
    ScriptGameData lua(store);
    lua.bind(vm);
    const char* first = R"(
      B = data.load("balance")
      assert(data.load("balance") == B, "one table per name")
      cart, spot, tools = B.cart, B.cart.spot, B.tools
      assert(getmetatable(spot) ~= nil and spot.y == 2, "a Vec")
      assert(#B.tools == 2 and B.tools[2].price == 40)
      assert(data.exists("balance") and not data.exists("nope"))
      heard = {}
      hook.Add("DataChanged", "t", function(name) heard[#heard + 1] = name end)
    )";
    ASSERT_TRUE(vm.runString(first, "first.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);

    writeLater(file, R"({ "// why": "a note for people", "cart": { "spot": { "x": 4, "y": 5, "z": 6 }, "slow": 0.5 },
                          "tools": [ { "id": "claw", "price": 15, "// price": "in coins" } ] })");
    EXPECT_EQ(lua.sync(), std::vector<std::string>{ "balance" });
    const char* after = R"(
      assert(B.cart == cart and B.cart.spot == spot, "the same tables, changed in place")
      assert(spot.x == 4 and cart.slow == 0.5)
      assert(B.tools == tools and #tools == 1 and tools[1].price == 15, "the list shrank in place")
      assert(B.gone == nil, "a key the file dropped goes")
      assert(B["// why"] == nil and tools[1]["// price"] == nil, "notes are not values")
      assert(heard[1] == "balance")
      B.cart.slow = 0.25
      assert(data.save("balance"))
    )";
    ASSERT_TRUE(vm.runString(after, "after.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    EXPECT_TRUE(lua.sync().empty()) << "the game's own save is not a change";
    nlohmann::json j;
    ASSERT_TRUE(store.load("balance", j));
    EXPECT_DOUBLE_EQ(j["cart"]["slow"].get<double>(), 0.25);
    EXPECT_EQ(j["cart"]["spot"], (nlohmann::json{ { "x", 4 }, { "y", 5 }, { "z", 6 } })) << "a Vec is written back as x, y, z";
    EXPECT_TRUE(j["tools"].is_array());
    EXPECT_EQ(j.value("// why", ""), "a note for people") << "data.save keeps the file's notes";
    EXPECT_EQ(j["tools"][0].value("// price", ""), "in coins");

    // A half-typed file keeps what the table had.
    writeLater(file, R"({ "cart": )");
    EXPECT_TRUE(lua.sync().empty());
    ASSERT_TRUE(vm.runString("assert(B.cart.slow == 0.25)", "kept.lua"));

    // A missing or broken file: nil and why, never an error.
    write(game / "data" / "teams.yml", "red: { main: 3 }\n");
    const char* missing = R"(
      local t, why = data.load("nope")
      assert(t == nil and type(why) == "string", "a missing file is nil, why")
      t, why = data.load("balance")
      assert(t == B, "a broken file after a good load: the table it had")
      assert(data.load("teams").red.main == 3, "a .yml file too")
    )";
    ASSERT_TRUE(vm.runString(missing, "missing.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);

    // A new round (khy.restart, every script again) reads the files afresh: new tables.
    writeLater(file, R"({ "cart": { "slow": 0.7 } })");
    lua.forget();
    const char* round = R"(
      local fresh = data.load("balance")
      assert(fresh ~= B and fresh.cart.slow == 0.7, "a new round: a new table from the file")
    )";
    ASSERT_TRUE(vm.runString(round, "round.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
}
#endif
