// Game data files (khy/GameData.h) and data.* for Lua (khy/ScriptGameData.h): load, save, list, live updates in place.

#include "TestEnv.h"
#include "khy/EditorData.h"
#include "khy/GameData.h"

#include <gtest/gtest.h>

#include <algorithm>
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

// The editor's Game data panel (khy/EditorData.h): every value a row, the schema's words and ranges, a change written
// to the file at once (History first), and the game's watch sees it.
TEST(GameData, EditorRowsEditTheFile) {
    const fs::path game = freshGame("khy_gamedata_editor_");
    const fs::path file = game / "data" / "balance.json";
    write(file, R"({ "// what": "KD's numbers", "cart": { "spot": { "x": 1, "y": 2, "z": 3 }, "slow": 0.8, "// slow": "Speed when full" },
                     "tools": [ { "id": "claw", "price": 12, "model": "claw.glb", "hand": "left" }, { "id": "sledge", "price": 40 } ],
                     "on": true })");
    write(game / "data" / "balance.schema.json", R"({ "/tools/*/price": { "label": "Price", "min": 0, "max": 500, "unit": "$", "default": 10 },
                                                     "/tools/*/model": { "kind": "model" },
                                                     "/tools/*/hand": { "choices": ["left", "right"] } })");
    GameData store;
    store.setFolder(game);
    EXPECT_EQ(store.list(), std::vector<std::string>{ "balance" }) << "the schema is not a data file";
    nlohmann::json seen;
    ASSERT_TRUE(store.load("balance", seen)); // the game has it loaded

    editor::DataEditor ed;
    int kept = 0;
    ed.beforeFirstWrite = [&](const fs::path& f) {
        ++kept;
        EXPECT_EQ(f.filename().string(), "balance.json");
    };
    ASSERT_TRUE(ed.open(store, "balance"));
    EXPECT_EQ(editor::DataEditor::schemaKey("/tools/12/price"), "/tools/*/price");
    const nlohmann::json named = nlohmann::json::parse(R"({ "/v/*/model": { "kind": "model" }, "/v/Roller/model": { "label": "R" } })");
    ASSERT_NE(editor::DataEditor::schemaFor(named, "/v/Bulldozer/model"), nullptr) << "* stands for a name too";
    EXPECT_EQ(editor::DataEditor::schemaFor(named, "/v/Roller/model")->value("label", ""), "R") << "the exact key first";
    EXPECT_EQ(editor::DataEditor::schemaFor(named, "/v/Roller/mass"), nullptr);
    std::vector<editor::Prop> rows = ed.props();
    auto row = [&](const std::string& section, const std::string& name) -> editor::Prop* {
        const auto it = std::find_if(rows.begin(), rows.end(), [&](const editor::Prop& p) { return p.section == section && p.name == name; });
        return it == rows.end() ? nullptr : &*it;
    };
    ASSERT_NE(row("balance", "on"), nullptr);
    EXPECT_EQ(row("balance", "on")->kind, editor::PropKind::Bool);
    EXPECT_EQ(row("balance", "// what"), nullptr) << "notes are not rows";
    ASSERT_NE(row("balance > cart", "spot"), nullptr);
    EXPECT_EQ(row("balance > cart", "spot")->kind, editor::PropKind::Vec3);
    ASSERT_NE(row("balance > cart", "slow"), nullptr);
    EXPECT_EQ(row("balance > cart", "slow")->tip, "Speed when full") << "a \"// key\" note is its row's tip";
    editor::Prop* price = row("balance > tools > claw", "Price");
    ASSERT_NE(price, nullptr) << "a list item by its id, a value by the schema's label";
    EXPECT_EQ(price->kind, editor::PropKind::Int);
    EXPECT_FLOAT_EQ(price->max, 500.0f);
    EXPECT_EQ(price->unit, "$");
    EXPECT_TRUE(price->reset.has_value());
    ASSERT_NE(row("balance > tools > claw", "model"), nullptr);
    EXPECT_EQ(row("balance > tools > claw", "model")->drop, "KHY_MODEL");
    ASSERT_NE(row("balance > tools > claw", "hand"), nullptr);
    EXPECT_EQ(row("balance > tools > claw", "hand")->choices.size(), 2u);
    ASSERT_NE(row("balance > tools > sledge", "Price"), nullptr);

    price->set(editor::PropValue(15));
    row("balance > cart", "slow")->set(editor::PropValue(0.5f));
    EXPECT_EQ(kept, 1) << "History keeps the file once, before the first change";
    EXPECT_TRUE(ed.lastError().empty()) << ed.lastError();
    EXPECT_EQ(std::get<int>(price->get()), 15);
    EXPECT_EQ(store.changed(), std::vector<std::string>{ "balance" }) << "the game's watch sees the panel's change";
    nlohmann::json j;
    ASSERT_TRUE(store.load("balance", j));
    EXPECT_EQ(j["tools"][0]["price"], 15);
    EXPECT_DOUBLE_EQ(j["cart"]["slow"].get<double>(), 0.5) << "0.5, not 0.5000000x";
    EXPECT_EQ(j.value("// what", ""), "KD's numbers") << "the notes stay";

    EXPECT_FALSE(ed.refresh()) << "its own write is not a change to read again";
    writeLater(file, R"({ "on": false })");
    EXPECT_TRUE(ed.refresh());
    rows = ed.props();
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_FALSE(std::get<bool>(rows[0].get()));
}

TEST(GameData, LikeEntriesTakeWhatTheyDoNotSet) {
    nlohmann::json doc = nlohmann::json::parse(R"({
      "tools": [ { "id": "claw", "name": "Claw hammer", "price": 12, "hold": { "up": 1, "fwd": 2 }, "clip": [ "a", "b" ], "// price": "coins" },
                 { "id": "hammer", "like": "claw", "name": "Hammer", "price": 0, "hold": { "up": 5 } },
                 { "id": "mallet", "like": "hammer" },
                 { "id": "a", "like": "b", "x": 1 }, { "id": "b", "like": "a", "y": 2 },
                 { "id": "lost", "like": "nobody" } ],
      "vehicles": { "Pickup": { "seats": 2, "mass": 1500 }, "Van": { "like": "Pickup", "mass": 2200 } } })");
    const nlohmann::json written = doc;
    GameData::fillLikes(doc);
    const nlohmann::json& t = doc["tools"];
    EXPECT_EQ(t[1]["name"], "Hammer") << "its own fields stay";
    EXPECT_EQ(t[1]["price"], 0);
    EXPECT_EQ(t[1]["clip"], (nlohmann::json{ "a", "b" })) << "fields it lacks come from claw";
    EXPECT_EQ(t[1]["hold"], (nlohmann::json{ { "up", 5 }, { "fwd", 2 } })) << "tables merge field by field";
    EXPECT_EQ(t[1]["id"], "hammer");
    EXPECT_FALSE(t[1].contains("// price")) << "notes are not copied";
    EXPECT_EQ(t[2]["name"], "Hammer") << "a like of a like";
    EXPECT_EQ(t[2]["price"], 0);
    EXPECT_EQ(t[2]["clip"], (nlohmann::json{ "a", "b" }));
    EXPECT_EQ(t[2]["like"], "hammer");
    EXPECT_EQ(t[5], written["tools"][5]) << "a like with no such sibling stays as written";
    EXPECT_TRUE(t[3].contains("x") && t[4].contains("y")) << "a loop ends";
    EXPECT_EQ(doc["vehicles"]["Van"]["seats"], 2) << "a table of tables: siblings by key";
    EXPECT_EQ(doc["vehicles"]["Van"]["mass"], 2200);

    nlohmann::json back = doc;
    GameData::dropLikes(back);
    EXPECT_EQ(back["tools"][1], written["tools"][1]) << "the file keeps only what differs";
    EXPECT_EQ(back["tools"][2], written["tools"][2]);
    EXPECT_EQ(back["vehicles"], written["vehicles"]);
    EXPECT_EQ(back["tools"][0], written["tools"][0]) << "the entry others are like is untouched";
    nlohmann::json again = back;
    GameData::fillLikes(again);
    EXPECT_EQ(again, doc) << "drop then fill gives the same tables";
}

TEST(GameData, EditorShowsWhatALikeEntryTakes) {
    const fs::path game = freshGame("khy_gamedata_like_");
    const fs::path file = game / "data" / "tools.json";
    write(file, R"([ { "id": "claw", "price": 12, "reach": 1.5 }, { "id": "hammer", "like": "claw", "price": 0 } ])");
    GameData store;
    store.setFolder(game);
    editor::DataEditor ed;
    ASSERT_TRUE(ed.open(store, "tools"));
    std::vector<editor::Prop> rows;
    auto row = [&](const std::string& section, const std::string& name) -> const editor::Prop* {
        rows = ed.props();
        for (const editor::Prop& p : rows)
            if (p.section == section && p.name == name) return &p;
        return nullptr;
    };
    const editor::Prop* reach = row("tools > hammer", "reach");
    ASSERT_NE(reach, nullptr) << "the hammer shows the claw's reach";
    EXPECT_NE(reach->tip.find("'claw'"), std::string::npos) << reach->tip;
    EXPECT_FLOAT_EQ(std::get<float>(reach->get()), 1.5f);
    reach->set(editor::PropValue(2.0f));
    nlohmann::json j;
    ASSERT_TRUE(store.load("tools", j));
    EXPECT_DOUBLE_EQ(j[1]["reach"].get<double>(), 2.0) << "a change makes it the hammer's own";
    EXPECT_DOUBLE_EQ(j[0]["reach"].get<double>(), 1.5) << "the claw keeps its own";
    const editor::Prop* own = row("tools > hammer", "reach");
    ASSERT_NE(own, nullptr);
    EXPECT_EQ(own->tip.find("'claw'"), std::string::npos) << "its own now: no 'from' tip";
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
    // One script name for every chunk: each script has its own globals (ScriptVM::pushEnv), and B is shared between them.
    const std::string script = "data_test.lua";
    ASSERT_TRUE(vm.runString(first, script)) << (vm.errors().empty() ? std::string() : vm.errors().back().message);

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
    ASSERT_TRUE(vm.runString(after, script)) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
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
    ASSERT_TRUE(vm.runString("assert(B.cart.slow == 0.25)", script));

    // A missing or broken file: nil and why, never an error.
    write(game / "data" / "teams.yml", "red: { main: 3 }\n");
    const char* missing = R"(
      local t, why = data.load("nope")
      assert(t == nil and type(why) == "string", "a missing file is nil, why")
      t, why = data.load("balance")
      assert(t == B, "a broken file after a good load: the table it had")
      assert(data.load("teams").red.main == 3, "a .yml file too")
    )";
    ASSERT_TRUE(vm.runString(missing, script)) << (vm.errors().empty() ? std::string() : vm.errors().back().message);

    // A new round (khy.restart, every script again) reads the files afresh: new tables.
    writeLater(file, R"({ "cart": { "slow": 0.7 } })");
    lua.forget();
    const char* round = R"(
      local fresh = data.load("balance")
      assert(fresh ~= B and fresh.cart.slow == 0.7, "a new round: a new table from the file")
    )";
    ASSERT_TRUE(vm.runString(round, script)) << (vm.errors().empty() ? std::string() : vm.errors().back().message);

    // "like": data.load fills the entry, data.save writes back only what differs.
    write(game / "data" / "tools.json", R"([ { "id": "claw", "price": 12, "reach": 1.5 }, { "id": "hammer", "like": "claw", "price": 0 } ])");
    const char* like = R"(
      local T = data.load("tools")
      assert(T[2].reach == 1.5 and T[2].price == 0 and T[2].id == "hammer", "the hammer takes the claw's reach")
      T[2].price = 3
      assert(data.save("tools"))
    )";
    ASSERT_TRUE(vm.runString(like, script)) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    nlohmann::json tools;
    ASSERT_TRUE(store.load("tools", tools));
    EXPECT_EQ(tools[1], (nlohmann::json{ { "id", "hammer" }, { "like", "claw" }, { "price", 3 } })) << tools.dump();
}
#endif
