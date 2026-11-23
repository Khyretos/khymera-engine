// docs/OVERRIDE_AND_PLUG_IN.md: every claim about overriding and plugging in that the guide makes about Lua is run here.

#include "kke/LuaAux.h"
#include "kke/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <string>
#include <vector>

namespace {

// A tiny "engine function" a script can call, and a way to see what a script said.
struct Rig {
    kke::ScriptVM vm;
    std::vector<double> said;
    Rig() {
        vm.registerFunction("test", "say", [this](lua_State* L) {
            said.push_back(luaL_checknumber(L, 1));
            return 0;
        });
        vm.registerFunction("boat", "speed", [](lua_State* L) {
            lua_pushnumber(L, 5.0);
            return 1;
        });
    }
};

} // namespace

TEST(OverrideGuide, ARegisteredFunctionRegisteredAgainReplacesTheFirst) {
    Rig r;
    ASSERT_TRUE(r.vm.runString("test.say(boat.speed())", "a"));
    r.vm.registerFunction("boat", "speed", [](lua_State* L) {
        lua_pushnumber(L, 9.0);
        return 1;
    });
    ASSERT_TRUE(r.vm.runString("test.say(boat.speed())", "b"));
    ASSERT_EQ(r.said.size(), 2u);
    EXPECT_EQ(r.said[0], 5.0);
    EXPECT_EQ(r.said[1], 9.0);
}

TEST(OverrideGuide, AScriptCannotReplaceAnEngineFunctionForEveryone) {
    Rig r;
    EXPECT_FALSE(r.vm.runString("boat.speed = function() return 99 end", "grab"));
    ASSERT_FALSE(r.vm.errors().empty());
    EXPECT_NE(r.vm.errors().back().message.find("read-only"), std::string::npos) << r.vm.errors().back().message;
    ASSERT_TRUE(r.vm.runString("test.say(boat.speed())", "look"));
    EXPECT_EQ(r.said.back(), 5.0);
}

TEST(OverrideGuide, AScriptWrapsAnEngineFunctionInALocalAndCallsTheOriginal) {
    Rig r;
    ASSERT_TRUE(r.vm.runString("local speed = boat.speed\n"
                               "local function fastSpeed() return speed() * 2 end\n"
                               "test.say(fastSpeed())", "wrap"));
    ASSERT_EQ(r.said.size(), 1u);
    EXPECT_EQ(r.said[0], 10.0);
}

TEST(OverrideGuide, AReplacementMadeForOtherScriptsGoesInShared) {
    Rig r;
    ASSERT_TRUE(r.vm.runString("local old = boat.speed\nshared.speed = function() return old() + 1 end", "one"));
    ASSERT_TRUE(r.vm.runString("test.say(shared.speed())", "two"));
    ASSERT_EQ(r.said.size(), 1u);
    EXPECT_EQ(r.said[0], 6.0);
}

TEST(OverrideGuide, WithoutIsolationAScriptReplacesTheFunctionForEveryone) {
    kke::ScriptVM::Limits limits;
    limits.isolateScripts = false;
    kke::ScriptVM vm(limits);
    std::vector<double> said;
    vm.registerFunction("test", "say", [&said](lua_State* L) { said.push_back(luaL_checknumber(L, 1)); return 0; });
    vm.registerFunction("boat", "speed", [](lua_State* L) { lua_pushnumber(L, 5.0); return 1; });
    ASSERT_TRUE(vm.runString("local old = boat.speed\nboat.speed = function() return old() + 1 end", "one"));
    ASSERT_TRUE(vm.runString("test.say(boat.speed())", "two"));
    ASSERT_EQ(said.size(), 1u);
    EXPECT_EQ(said[0], 6.0);
}

TEST(OverrideGuide, AHookOfYourOwnReachesEveryScript) {
    Rig r;
    ASSERT_TRUE(r.vm.runString("hook.Add('Boarded', 'a', function(n) test.say(n) end)", "listener"));
    ASSERT_TRUE(r.vm.runString("hook.Run('Boarded', 3)", "sender"));
    ASSERT_EQ(r.said.size(), 1u);
    EXPECT_EQ(r.said[0], 3.0);
}
