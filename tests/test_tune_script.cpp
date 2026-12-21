// Game settings scripts declare and the editor edits (khy/TuneScript.h, gap G6): tune.flag, tune.number, tuning.json.

#include "TestEnv.h"
#include "khy/DataFile.h"
#include "khy/GameData.h"
#include "khy/TuneScript.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#if KHY_ENABLE_LUA
#include "khy/LuaAux.h"
#include "khy/ScriptVM.h"

#include <lua.h>
#endif

using namespace khy;
namespace fs = std::filesystem;

namespace {
fs::path freshFolder(const char* name) {
    const fs::path dir = khy_test::tempRoot() /
                         (std::string(name) + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directories(dir);
    return dir;
}
std::string readAll(const fs::path& file) {
    std::ifstream in(file);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}
} // namespace

TEST(TuneScript, DefaultsUntilSetThenSavedAndReadBack) {
    const fs::path dir = freshFolder("khy_tune_");
    ScriptTune tune;
    EXPECT_EQ(loadTuneFile(tune, dir), 0) << "no tuning.json yet";
    Tunable sword;
    sword.key = "weapons.sword";
    sword.kind = Tunable::Kind::Flag;
    sword.fallback = 1.0;
    EXPECT_EQ(tune.declare(sword).value, 1.0);
    Tunable jump;
    jump.key = "jump";
    jump.kind = Tunable::Kind::Number;
    jump.fallback = 11.0; jump.min = 4.0; jump.max = 20.0;
    EXPECT_EQ(tune.declare(jump).value, 11.0);

    std::string error;
    ASSERT_TRUE(tune.set("weapons.sword", 0.0, &error)) << error;
    ASSERT_TRUE(tune.set("jump", 99.0, &error)) << error;
    EXPECT_EQ(tune.find("jump")->value, 20.0) << "clamped to the range";
    const std::string text = readAll(dir / "tuning.json");
    EXPECT_NE(text.find("\"weapons.sword\": false"), std::string::npos) << text;
    EXPECT_NE(text.find("\"jump\": 20"), std::string::npos) << text;

    // Declared again (the next frame): the value set in the editor stays.
    EXPECT_EQ(tune.declare(sword).value, 0.0);

    // Another run of the game reads it back.
    ScriptTune again;
    EXPECT_EQ(loadTuneFile(again, dir), 2);
    EXPECT_EQ(again.declare(sword).value, 0.0);
    EXPECT_EQ(again.declare(jump).value, 20.0);

    // Reset: the key leaves the file and the default is back.
    ASSERT_TRUE(again.reset("jump", &error)) << error;
    EXPECT_EQ(again.find("jump")->value, 11.0);
    EXPECT_EQ(readAll(dir / "tuning.json").find("jump"), std::string::npos);
    EXPECT_FALSE(again.set("nothing", 1.0, &error));
    fs::remove_all(dir);
}

#if KHY_ENABLE_LUA
TEST(TuneScript, FlagAndNumberInLua) {
    const fs::path dir = freshFolder("khy_tune_lua_");
    {
        std::ofstream f(dir / "tuning.json");
        f << "{ \"weapons.bow\": false, \"speed\": 7 }";
    }
    ScriptTune tune;
    ASSERT_EQ(loadTuneFile(tune, dir), 2);
    ScriptVM vm;
    bindTune(vm, tune);
    std::vector<std::string> said;
    vm.registerFunction("test", "say", [&said](lua_State* L) {
        said.emplace_back(lua_tostring(L, 1));
        return 0;
    });
    ASSERT_TRUE(vm.reloadString(R"(
        test.say(tostring(tune.flag("weapons.bow", true, "Bow", "The hero can shoot")))
        test.say(tostring(tune.flag("weapons.sword", true, "Sword")))
        test.say(tostring(tune.number("speed", 5, 1, 12, "Walk speed")))
        test.say(tostring(tune.get("nothing")))
        test.say(tostring(tune.get("speed")))
    )", "tune_test.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    ASSERT_EQ(said.size(), 5u);
    EXPECT_EQ(said[0], "false");
    EXPECT_EQ(said[1], "true");
    EXPECT_EQ(said[2], "7.0");
    EXPECT_EQ(said[3], "nil");
    EXPECT_EQ(said[4], "7.0");
    ASSERT_EQ(tune.list.size(), 3u);
    EXPECT_EQ(tune.list[0].label, "Bow");
    EXPECT_EQ(tune.list[0].hint, "The hero can shoot");
    EXPECT_TRUE(tune.list[0].saved);
    EXPECT_FALSE(tune.list[1].saved);
    // G140: each setting knows the script that declared it, so the editor shows it on that script's page.
    for (const Tunable& t : tune.list) EXPECT_EQ(t.source, "tune_test.lua") << t.key;
    fs::remove_all(dir);
}
#endif

#if KHY_ENABLE_LUA
// KD 2026-12-06 (Kees: everything editable in the editor): a tool's model file, its holster slot and its clip are words,
// so tune.text is a box to type in, or a pick list with choices; saved in tuning.json with the numbers and flags.
TEST(TuneScript, TextSettingsTypedOrPickedAndKept) {
    const fs::path dir = freshFolder("khy_tune_text_");
    {
        std::ofstream f(dir / "tuning.json");
        f << "{ \"tool.slot\": \"hip_left\", \"tool.clip\": \"pocket\", \"speed\": 7 }";
    }
    ScriptTune tune;
    ASSERT_EQ(loadTuneFile(tune, dir), 3);
    ScriptVM vm;
    bindTune(vm, tune);
    std::vector<std::string> said;
    vm.registerFunction("test", "say", [&said](lua_State* L) {
        said.emplace_back(lua_tostring(L, 1));
        return 0;
    });
    ASSERT_TRUE(vm.reloadString(R"(
        test.say(tune.text("tool.model", "models/hammer.obj", "Model", "The file the tool is drawn with"))
        test.say(tune.text("tool.slot", "hip_right", "Holster", "Where it hangs", { "hip_right", "hip_left", "back" }))
        test.say(tune.text("tool.clip", "Sword_Attack", "Swing clip", nil, { "Sword_Attack", "Axe_Chop" }))
        test.say(tostring(tune.get("tool.slot")))
    )", "tools.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    ASSERT_EQ(said.size(), 4u);
    EXPECT_EQ(said[0], "models/hammer.obj"); // the default: nothing saved
    EXPECT_EQ(said[1], "hip_left");          // the saved choice
    EXPECT_EQ(said[2], "Sword_Attack");      // "pocket" is not one of its choices: the default
    EXPECT_EQ(said[3], "hip_left");
    ASSERT_EQ(tune.list.size(), 3u);
    EXPECT_EQ(tune.list[1].choices.size(), 3u);

    std::string error;
    ASSERT_TRUE(tune.setText("tool.model", "POLYGON_Town/SM_Item_Hammer_01", &error)) << error;
    ASSERT_TRUE(tune.setText("tool.slot", "pocket", &error)) << error; // not a choice: stays the default
    EXPECT_EQ(tune.find("tool.slot")->text, "hip_right");
    EXPECT_FALSE(tune.setText("speed", "fast", &error)); // not a text setting
    const std::string text = readAll(dir / "tuning.json");
    EXPECT_NE(text.find("\"tool.model\": \"POLYGON_Town/SM_Item_Hammer_01\""), std::string::npos) << text;
    EXPECT_NE(text.find("\"speed\": 7"), std::string::npos) << text; // the numbers stay

    // Declared again: the words set in the editor stay; another run reads them back; reset gives the default.
    vm.reloadString(R"(test.say(tune.text("tool.model", "models/hammer.obj")))", "tools.lua");
    EXPECT_EQ(said.back(), "POLYGON_Town/SM_Item_Hammer_01");
    ScriptTune again;
    ASSERT_GE(loadTuneFile(again, dir), 3);
    Tunable model;
    model.key = "tool.model";
    model.kind = Tunable::Kind::Text;
    model.fallbackText = "models/hammer.obj";
    EXPECT_EQ(again.declare(model).text, "POLYGON_Town/SM_Item_Hammer_01");
    ASSERT_TRUE(again.reset("tool.model", &error)) << error;
    EXPECT_EQ(again.find("tool.model")->text, "models/hammer.obj");
    EXPECT_EQ(readAll(dir / "tuning.json").find("tool.model"), std::string::npos);

    // A default that is not among the choices is the script's mistake, said at once.
    EXPECT_FALSE(vm.reloadString(R"(tune.text("x", "c", "X", nil, { "a", "b" }))", "bad.lua"));
    fs::remove_all(dir);
}
#endif

#if KHY_ENABLE_LUA
// Editor-first audit (Kees 2026-12-06: every tunable editable in the editor): a game's whole balance table, nested tables
// and arrays included, becomes settings with one call; saved values reach the table, and so does each change made after.
TEST(TuneScript, AWholeTableBecomesSettingsAndFollowsTheEditor) {
    const fs::path dir = freshFolder("khy_tune_table_");
    {
        std::ofstream f(dir / "tuning.json");
        f << "{ \"balance.tools.claw.power\": 3 }";
    }
    ScriptTune tune;
    ASSERT_EQ(loadTuneFile(tune, dir), 1);
    ScriptVM vm;
    bindTune(vm, tune);
    std::vector<std::string> said;
    vm.registerFunction("test", "say", [&said](lua_State* L) {
        said.emplace_back(luaL_tolstring(L, 1, nullptr));
        lua_pop(L, 1);
        return 0;
    });
    ASSERT_TRUE(vm.reloadString(R"(
        B = { tools = { claw = { power = 1, reach = 0.8, steel = false, name = "Claw" } }, gravity = 1.6, steps = { 2, 4 }, kit = { { id = "magnet", kg = 5 } },
              pay = function(m) return m end }
        local same = tune.table("balance", B, "Balance")
        test.say(tostring(same == B))
        test.say(tostring(B.tools.claw.power))
        shared.B = B
    )", "balance.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    const std::string show = "local B = shared.B test.say(tostring(B.gravity) .. ' ' .. tostring(B.tools.claw.steel) .. ' ' .. tostring(B.steps[2]))";
    ASSERT_EQ(said.size(), 2u);
    EXPECT_EQ(said[0], "true");
    EXPECT_EQ(said[1], "3"); // the saved value, written into the table
    // Numbers and flags only (the name and the function are not settings), sorted, each with its path.
    std::vector<std::string> keys;
    keys.reserve(tune.list.size());
    for (const Tunable& t : tune.list) keys.push_back(t.key);
    EXPECT_EQ(keys, (std::vector<std::string>{ "balance.gravity", "balance.kit.magnet.kg", "balance.steps.1", "balance.steps.2", "balance.tools.claw.power",
                                               "balance.tools.claw.reach", "balance.tools.claw.steel" }));
    const Tunable* reach = tune.find("balance.tools.claw.reach");
    ASSERT_NE(reach, nullptr);
    EXPECT_DOUBLE_EQ(reach->max, 0.8 * 4.0);
    EXPECT_EQ(reach->label, "reach");
    EXPECT_EQ(reach->source, "balance.lua");
    EXPECT_EQ(tune.find("balance.tools.claw.steel")->kind, Tunable::Kind::Flag);
    // The editor changes them: the table has the new values at once.
    ASSERT_TRUE(tune.set("balance.gravity", 2.5));
    ASSERT_TRUE(tune.set("balance.tools.claw.steel", 1.0));
    ASSERT_TRUE(tune.set("balance.steps.2", 6.0));
    ASSERT_TRUE(vm.runString(show, "show.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    ASSERT_EQ(said.size(), 3u);
    EXPECT_EQ(said[2], "2.5 true 6");
    ASSERT_TRUE(tune.reset("balance.gravity"));
    ASSERT_TRUE(vm.runString(show, "show.lua"));
    EXPECT_EQ(said[3], "1.6 true 6");
    EXPECT_NE(readAll(dir / "tuning.json").find("balance.steps.2"), std::string::npos);
    fs::remove_all(dir);
}

TEST(TuneScript, DataSettingsLiveInTheDataFile) {
    const fs::path dir = freshFolder("khy_tune_data_");
    fs::create_directories(dir / "data");
    {
        std::ofstream f(dir / "tuning.json");
        f << R"({ "carry.hang.up": 3, "other": 1 })"; // carry.hang.up tuned before the table moved to a file
    }
    {
        std::ofstream f(dir / "data" / "balance.json");
        f << R"({ "carry": { "hang": { "up": 1, "fwd": 2 }, "on": true, "// on": "Carry at all", "clip": "walk" },
                  "tools": [ { "id": "claw", "price": 12, "reach": 1.5 }, { "id": "hammer", "like": "claw", "price": 0 } ] })";
    }
    GameData data;
    data.setFolder(dir);
    ScriptTune tune;
    ASSERT_EQ(loadTuneFile(tune, dir), 2);
    tune.data = &data;
    ScriptVM vm;
    bindTune(vm, tune);
    std::vector<std::string> said;
    vm.registerFunction("test", "say", [&said](lua_State* L) {
        said.emplace_back(luaL_tolstring(L, 1, nullptr));
        lua_pop(L, 1);
        return 0;
    });
    ASSERT_TRUE(vm.reloadString(R"(
        test.say(tostring(tune.data("carry", "balance", "/carry", "Carry")))
        test.say(tostring(tune.data("tool_hammer", "balance", "/tools/1")))
        local none, why = tune.data("x", "balance", "/nope")
        test.say(tostring(none) .. " " .. tostring(why ~= nil))
    )", "tuning.lua")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    ASSERT_EQ(said.size(), 3u);
    EXPECT_EQ(said[0], "4") << "hang.fwd, hang.up, on, clip";
    EXPECT_EQ(said[1], "3") << "like, price, and the claw's reach (its id is not a setting)";
    EXPECT_EQ(said[2], "nil true");
    auto file = [&] {
        nlohmann::json j;
        EXPECT_TRUE(datafile::loadFile(dir / "data" / "balance.json", j));
        return j;
    };
    const Tunable* up = tune.find("carry.hang.up");
    ASSERT_NE(up, nullptr);
    EXPECT_DOUBLE_EQ(up->value, 3.0) << "the value tuned before wins once";
    EXPECT_FALSE(up->saved) << "no reset arrow: the file is its home";
    EXPECT_EQ(file()["carry"]["hang"]["up"], 3) << "moved into the file, still a whole number";
    EXPECT_EQ(readAll(dir / "tuning.json").find("carry.hang.up"), std::string::npos) << "and out of tuning.json";
    EXPECT_NE(readAll(dir / "tuning.json").find("other"), std::string::npos) << "other keys stay";
    EXPECT_NE(tune.find("carry.on")->hint.find("Carry at all"), std::string::npos) << "a // note is its hint";
    EXPECT_EQ(tune.find("carry.on")->kind, Tunable::Kind::Flag);
    EXPECT_EQ(tune.find("carry.clip")->kind, Tunable::Kind::Text);

    // The editor's Game settings write the file, never tuning.json.
    ASSERT_TRUE(tune.set("carry.hang.fwd", 2.5));
    ASSERT_TRUE(tune.setText("carry.clip", "run"));
    ASSERT_TRUE(tune.set("tool_hammer.reach", 2.0));
    nlohmann::json j = file();
    EXPECT_DOUBLE_EQ(j["carry"]["hang"]["fwd"].get<double>(), 2.5);
    EXPECT_EQ(j["carry"]["clip"], "run");
    EXPECT_DOUBLE_EQ(j["tools"][1]["reach"].get<double>(), 2.0) << "the hammer's own now";
    EXPECT_DOUBLE_EQ(j["tools"][0]["reach"].get<double>(), 1.5);
    EXPECT_EQ(readAll(dir / "tuning.json").find("fwd"), std::string::npos);
    EXPECT_TRUE(tune.reset("carry.hang.fwd")) << "nothing to go back to";
    EXPECT_DOUBLE_EQ(tune.find("carry.hang.fwd")->value, 2.5);

    // The file changed elsewhere (Game data, a text editor): the settings follow.
    j["carry"]["hang"]["fwd"] = 7;
    j["carry"]["on"] = false;
    tune.fromData("balance", j);
    EXPECT_DOUBLE_EQ(tune.find("carry.hang.fwd")->value, 7.0);
    EXPECT_DOUBLE_EQ(tune.find("carry.on")->value, 0.0);
    fs::remove_all(dir);
}
#endif
