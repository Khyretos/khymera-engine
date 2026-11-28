// Game settings scripts declare and the editor edits (kke/TuneScript.h, gap G6): tune.flag, tune.number, tuning.json.

#include "kke/TuneScript.h"

#include <gtest/gtest.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#if KKE_ENABLE_LUA
#include "kke/ScriptVM.h"

#include <lua.h>
#endif

using namespace kke;
namespace fs = std::filesystem;

namespace {
fs::path freshFolder(const char* name) {
    const fs::path dir = fs::temp_directory_path() /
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
    const fs::path dir = freshFolder("kke_tune_");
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
    jump.fallback = 11.0, jump.min = 4.0, jump.max = 20.0;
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

#if KKE_ENABLE_LUA
TEST(TuneScript, FlagAndNumberInLua) {
    const fs::path dir = freshFolder("kke_tune_lua_");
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
