#include "TestEnv.h"
#include "khy/DevTools.h"
#include "khy/Steps.h"
#include "khy/LuaAux.h"
#include "khy/Profiler.h"
#include "khy/Random.h"
#include "khy/ScriptBodySpawn.h"
#include "khy/ScriptCalls.h"
#include "khy/ScriptStore.h"
#include "khy/UserData.h"
#include "khy/ScriptTables.h"
#include "khy/ScriptVM.h"
#include "khy/modules/ScriptModule.h"

#include <gtest/gtest.h>
#include <stdexcept>
#include <nlohmann/json.hpp>
#include <lua.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include "TestOptional.h"

using namespace khy;

namespace {
// setenv/unsetenv are POSIX; Windows has _putenv_s ("" removes it).
void setEnv(const char* name, const std::string& value) {
#if defined(_WIN32)
    _putenv_s(name, value.c_str());
#else
    if (value.empty()) unsetenv(name);
    else setenv(name, value.c_str(), 1);
#endif
}
// A script's own global (scripts are isolated: each has its own _ENV).
double globalNumber(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    const double v = lua_tonumber(vm.state(), -1);
    lua_pop(vm.state(), 2);
    return v;
}
bool globalBool(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    const bool v = lua_toboolean(vm.state(), -1);
    lua_pop(vm.state(), 2);
    return v;
}
std::string globalString(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
    lua_pop(vm.state(), 2);
    return v;
}
bool isNil(ScriptVM& vm, const char* name) {
    lua_getglobal(vm.state(), name);
    const bool nil = lua_isnil(vm.state(), -1);
    lua_pop(vm.state(), 1);
    return nil;
}
std::string writeTemp(const std::string& name, const std::string& code) {
    const std::string path = ::testing::TempDir() + name;
    std::ofstream(path) << code;
    return path;
}
} // namespace

TEST(ScriptVM, HooksRunWithArgumentsInOrder) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString(R"(
        total = 0
        order = ""
        hook.Add("Think", "a", function(dt) total = total + dt; order = order .. "a" end)
        hook.Add("Think", "b", function(dt) total = total + dt * 10; order = order .. "b" end)
    )"));
    vm.callHook("Think", 0.5);
    EXPECT_DOUBLE_EQ(globalNumber(vm, "total"), 5.5);
    EXPECT_EQ(vm.hookCount("Think"), 2u);
    ASSERT_TRUE(vm.runString(R"(hook.Remove("Think", "a"))"));
    EXPECT_EQ(vm.hookCount("Think"), 1u);
}

TEST(ScriptVM, AFailingHookDoesNotStopTheOthers) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString(R"(
        ran = 0
        hook.Add("Tick", "bad", function() error("boom") end)
        hook.Add("Tick", "good", function() ran = ran + 1 end)
    )", "mygame.lua"));
    vm.callHook("Tick", 0.016, 1);
    vm.callHook("Tick", 0.016, 2);
    EXPECT_EQ(globalNumber(vm, "ran", "mygame.lua"), 2.0);
    ASSERT_EQ(vm.errors().size(), 2u);
    EXPECT_EQ(vm.errors()[0].source, "mygame.lua");
    EXPECT_NE(vm.errors()[0].message.find("boom"), std::string::npos);
    EXPECT_NE(vm.errors()[0].message.find("mygame.lua:3"), std::string::npos) << vm.errors()[0].message; // file:line
}

TEST(ScriptVM, SyntaxErrorIsReportedNotFatal) {
    ScriptVM vm;
    EXPECT_FALSE(vm.runString("this is not lua", "broken.lua"));
    ASSERT_EQ(vm.errors().size(), 1u);
    EXPECT_TRUE(vm.runString("x = 1"));
}

TEST(ScriptVM, EndlessLoopIsStopped) {
    ScriptVM::Limits lim;
    lim.instructionsPerCall = 2'000'000;
    ScriptVM vm(lim);
    EXPECT_FALSE(vm.runString("while true do end", "loop.lua"));
    ASSERT_FALSE(vm.errors().empty());
    EXPECT_NE(vm.errors().back().message.find("too long"), std::string::npos) << vm.errors().back().message;
    // And inside a hook: stopped, the VM still works afterwards.
    ASSERT_TRUE(vm.runString(R"(hook.Add("Think", "spin", function() while true do end end))"));
    vm.callHook("Think", 0.1);
    EXPECT_TRUE(vm.runString("after = 42"));
    EXPECT_EQ(globalNumber(vm, "after"), 42.0);
}

// The editor's Problems panel jumps to the loop the budget stopped (khy/Diagnostic.h).
TEST(ScriptVM, RunawayStopSaysWhere) {
    ScriptVM::Limits lim;
    lim.instructionsPerCall = 2'000'000;
    ScriptVM vm(lim);
    ASSERT_TRUE(vm.runString("local n = 0\nhook.Add(\"Think\", \"spin\", function()\n  while true do\n    n = n + 1\n  end\nend)\n", "games/x/spin.lua"));
    vm.callHook("Think", 0.1);
    ASSERT_FALSE(vm.errors().empty());
    const ScriptVM::Error& e = vm.errors().back();
    EXPECT_EQ(e.kind, ScriptVM::Error::Kind::Runaway);
    EXPECT_EQ(e.file, "games/x/spin.lua");
    EXPECT_GE(e.line, 3);
    EXPECT_LE(e.line, 5);
    EXPECT_EQ(e.message.rfind("games/x/spin.lua:", 0), 0u) << e.message; // file:line: first, for log readers
    const Diagnostic d = ScriptVM::toDiagnostic(e);
    EXPECT_EQ(d.source, "lua-runtime");
    EXPECT_EQ(d.code, "R001");
    EXPECT_EQ(d.file, "games/x/spin.lua");
    EXPECT_EQ(d.range.line, e.line);
    EXPECT_EQ(d.severity, Severity::Error);
    EXPECT_EQ(d.message.find("games/x/spin.lua"), std::string::npos) << d.message; // the place is in the range, not the text
    EXPECT_FALSE(d.tip.empty());
}

TEST(ScriptVM, ErrorsBecomeDiagnostics) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString("function boom()\n  local t = nil\n  return t.x\nend\nhook.Add(\"Think\", \"b\", function() boom() end)\n", "games/x/boom.lua"));
    vm.callHook("Think", 0.1);
    ASSERT_EQ(vm.diagnostics().size(), 1u);
    const Diagnostic d = vm.diagnostics()[0];
    EXPECT_EQ(d.code, "R003");
    EXPECT_EQ(d.file, "games/x/boom.lua");
    EXPECT_EQ(d.range.line, 3);
    EXPECT_NE(d.message.find("attempt to index"), std::string::npos) << d.message;
    // The traceback's Lua frames come along as related places: boom, then the hook.
    ASSERT_FALSE(d.related.empty());
    EXPECT_EQ(d.related[0].file, "games/x/boom.lua");
    EXPECT_EQ(d.related[0].line, 3);

    ScriptVM::Limits lim;
    lim.memoryBytes = size_t{4} * 1024 * 1024;
    ScriptVM hog(lim);
    EXPECT_FALSE(hog.runString("local t = {} for i = 1, 1e8 do t[i] = string.rep('x', 100) .. i end", "hog.lua"));
    ASSERT_FALSE(hog.errors().empty());
    EXPECT_EQ(hog.errors().back().kind, ScriptVM::Error::Kind::OutOfMemory);
    EXPECT_EQ(ScriptVM::toDiagnostic(hog.errors().back()).code, "R002");

    ScriptVM y;
    EXPECT_FALSE(y.runString("coroutine.yield()", "y.lua"));
    ASSERT_FALSE(y.errors().empty());
    EXPECT_EQ(ScriptVM::toDiagnostic(y.errors().back()).code, "R004");
}

TEST(ScriptVM, MemoryIsCapped) {
    ScriptVM::Limits lim;
    lim.memoryBytes = size_t{4} * 1024 * 1024;
    ScriptVM vm(lim);
    EXPECT_FALSE(vm.runString("local t = {} for i = 1, 1e8 do t[i] = string.rep('x', 100) .. i end", "hog.lua"));
    ASSERT_FALSE(vm.errors().empty());
    EXPECT_NE(vm.errors().back().message.find("memory"), std::string::npos) << vm.errors().back().message;
    EXPECT_LE(vm.memoryUsed(), lim.memoryBytes);
    EXPECT_TRUE(vm.runString("ok = true"));
}

TEST(ScriptVM, SandboxHasNoFileOrOsAccess) {
    ScriptVM vm;
    EXPECT_TRUE(isNil(vm, "io"));
    EXPECT_TRUE(isNil(vm, "os"));
    EXPECT_TRUE(isNil(vm, "debug"));
    EXPECT_TRUE(isNil(vm, "package"));
    EXPECT_TRUE(isNil(vm, "require"));
    EXPECT_TRUE(isNil(vm, "dofile"));
    EXPECT_TRUE(isNil(vm, "loadfile"));
    EXPECT_TRUE(isNil(vm, "load"));
    EXPECT_TRUE(vm.runString("dumped = string.dump == nil"));
    EXPECT_TRUE(globalBool(vm, "dumped"));
}

TEST(ScriptVM, TimersSimpleAndRepeating) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString(R"(
        once, rep = 0, 0
        timer.Simple(1.0, function() once = once + 1 end)
        timer.Create("r", 0.5, 3, function() rep = rep + 1 end)
    )"));
    vm.updateTimers(0.4);
    EXPECT_EQ(globalNumber(vm, "once"), 0.0);
    vm.updateTimers(0.5);
    EXPECT_EQ(globalNumber(vm, "rep"), 1.0);
    vm.updateTimers(1.0);
    EXPECT_EQ(globalNumber(vm, "once"), 1.0);
    EXPECT_EQ(globalNumber(vm, "rep"), 2.0);
    for (const double t : khy::stepsBelow<double>(1.1, 5.0, 0.1)) vm.updateTimers(t);
    EXPECT_EQ(globalNumber(vm, "once"), 1.0);
    EXPECT_EQ(globalNumber(vm, "rep"), 3.0); // 3 repetitions, then gone
}

TEST(ScriptVM, ReloadReplacesAScriptsHooksAndTimers) {
    ScriptVM vm;
    std::vector<std::string> unloaded;
    vm.onUnload = [&](const std::string& s) { unloaded.push_back(s); };
    const std::string path = writeTemp("khy_reload_test.lua", R"(
        hook.Add("Think", "count", function() hits = (hits or 0) + 1 end)
        timer.Create("t", 10, 0, function() end)
    )");
    ASSERT_TRUE(vm.runFile(path));
    ASSERT_TRUE(vm.runString(R"(hook.Add("Think", "other", function() end))", "other.lua"));
    EXPECT_EQ(vm.hookCount("Think"), 2u);
    std::ofstream(path) << R"(hook.Add("Think", "count", function() hits = (hits or 0) + 100 end))";
    ASSERT_TRUE(vm.reloadFile(path));
    EXPECT_EQ(vm.hookCount("Think"), 2u); // replaced, not duplicated; other.lua untouched
    ASSERT_EQ(unloaded.size(), 1u);
    EXPECT_EQ(unloaded[0], path);
    vm.callHook("Think", 0.0);
    EXPECT_EQ(globalNumber(vm, "hits", path), 100.0); // a fresh environment: hits started from nil again
    ASSERT_TRUE(vm.runString("timerGone = not timer.Exists('t')"));
    EXPECT_TRUE(globalBool(vm, "timerGone"));
    std::remove(path.c_str());
}

TEST(ScriptVM, AScriptLoadedAfterInitGetsItsInitAtOnce) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString(R"(shared.n = 0 hook.Add("Init", "first", function() shared.n = shared.n + 1 end))", "first.lua"));
    vm.callHook("Init");
    const std::string path = writeTemp("khy_late_init_test.lua", R"(hook.Add("Init", "late", function() shared.n = shared.n + 10 end))");
    ASSERT_TRUE(vm.runFile(path)); // new while the game runs: only its own Init
    ASSERT_TRUE(vm.runString("a = shared.n"));
    EXPECT_EQ(globalNumber(vm, "a"), 11.0);
    std::ofstream(path) << R"(hook.Add("Init", "late", function() shared.n = shared.n + 100 end))";
    ASSERT_TRUE(vm.reloadFile(path)); // saved again: applied again
    ASSERT_TRUE(vm.runString("b = shared.n"));
    EXPECT_EQ(globalNumber(vm, "b"), 111.0);
    std::remove(path.c_str());
}

TEST(ScriptVM, BoundFunctionsAndVec) {
    ScriptVM vm;
    glm::vec3 got(0.0f);
    vm.registerFunction("test", "take", [&](lua_State* L) { got = ScriptVM::toVec3(L, 1); return 0; });
    vm.registerFunction("test", "give", [](lua_State* L) { ScriptVM::pushVec3(L, glm::vec3(1, 2, 3)); return 1; });
    vm.registerFunction("test", "fail", [](lua_State* L) { return luaL_error(L, "bad argument from C++"); });
    ASSERT_TRUE(vm.runString(R"(
        local v = test.give() * 2 + Vec(1, 0, 0)
        test.take(v)
        len = Vec(3, 4, 0):length()
        ok, msg = pcall(test.fail)
    )"));
    EXPECT_EQ(got, glm::vec3(3, 4, 6));
    EXPECT_EQ(globalNumber(vm, "len"), 5.0);
    EXPECT_NE(globalString(vm, "msg").find("bad argument"), std::string::npos);
}

// Kees 2026-12-19 (game C++ without an engine rebuild): a hot module's Lua functions are taken back before its code goes
// (releaseFunctions in its shutdown) and the new build's land in the same slots, so a script that kept one calls the new.
TEST(ScriptVM, ReleasedFunctionsAnswerAnErrorAndComeBackInTheSameSlot) {
    ScriptVM vm;
    auto build = [&](int version) {
        vm.registerFunction("carry", "version", [version](lua_State* L) { lua_pushinteger(L, version); return 1; });
        vm.registerFunction("carry", "twice", [version](lua_State* L) { lua_pushinteger(L, 2 * version); return 1; });
    };
    build(1);
    vm.registerFunction("other", "seven", [](lua_State* L) { lua_pushinteger(L, 7); return 1; });
    ASSERT_TRUE(vm.runString("kept = carry.version; first = kept()"));
    EXPECT_EQ(globalNumber(vm, "first"), 1.0);
    EXPECT_EQ(vm.releaseFunctions("carry"), 2u);
    EXPECT_EQ(vm.releaseFunctions("carry"), 0u) << "nothing left to take back";
    ASSERT_TRUE(vm.runString("ok, msg = pcall(kept); still = other.seven()"));
    EXPECT_FALSE(globalBool(vm, "ok"));
    EXPECT_NE(globalString(vm, "msg").find("not there now"), std::string::npos) << globalString(vm, "msg");
    EXPECT_EQ(globalNumber(vm, "still"), 7.0) << "other tables keep theirs";
    build(2);
    ASSERT_TRUE(vm.runString("again = kept(); fresh = carry.twice()"));
    EXPECT_EQ(globalNumber(vm, "again"), 2.0) << "the kept function calls the new build";
    EXPECT_EQ(globalNumber(vm, "fresh"), 4.0);
}

// Row 114 (parked until a game hands Lua about 1000 vectors a frame): the engine counts every Vec it makes, and with
// KHY_LUA_VECTOR_STATS=where the Lua line that asked, so one PC run says whether the row should come back.
TEST(ScriptVM, TheEngineCountsTheVectorsItHandsLuaAndWhichLineAsked) {
    ScriptVM vm;
    vm.registerFunction("test", "give", [](lua_State* L) { ScriptVM::pushVec3(L, glm::vec3(1, 2, 3)); return 1; });
    const uint64_t before = ScriptVM::vectorsMade();
    ScriptVM::countVectorSources(true);
    ASSERT_TRUE(vm.runString("for i = 1, 7 do local v = test.give() end\nlocal w = Vec(1, 2, 3)", "vectors_test"));
    ScriptVM::countVectorSources(false);
    EXPECT_EQ(ScriptVM::vectorsMade() - before, 7u) << "seven from the engine; Vec() made in Lua is not the engine's";
    bool found = false;
    for (const auto& [where, n] : ScriptVM::vectorSources(5))
        if (where == "vectors_test:1" && n >= 7) found = true;
    EXPECT_TRUE(found) << "line 1 of the chunk asked for all seven";
    ASSERT_TRUE(vm.runString("local v = test.give()", "vectors_test_off"));
    for (const auto& [where, n] : ScriptVM::vectorSources(50)) EXPECT_EQ(where.find("vectors_test_off"), std::string::npos) << "not counted while off";
}

// G517: players 2-4 get the player.* API in their own tables from the same code (TableRedirect while registering).
TEST(ScriptVM, ATableRedirectSendsRegistrationsToAnotherTable) {
    ScriptVM vm;
    auto make = [&](int who) { vm.registerFunction("player", "who", [who](lua_State* L) { lua_pushinteger(L, who); return 1; }); };
    make(1);
    {
        const ScriptVM::TableRedirect into(vm, "player", "player2");
        make(2);
        vm.registerFunction("other", "same", [](lua_State* L) { lua_pushinteger(L, 7); return 1; }); // other tables as asked
    }
    {
        const ScriptVM::TableRedirect same(vm, "player", "player"); // to itself: nothing changes
        vm.registerFunction("player", "also", [](lua_State* L) { lua_pushinteger(L, 3); return 1; });
    }
    make(1); // the redirect ended with its scope
    ASSERT_TRUE(vm.runString("a = player.who() b = player2.who() c = other.same() d = player.also() e = player2.also == nil"));
    EXPECT_EQ(globalNumber(vm, "a"), 1.0);
    EXPECT_EQ(globalNumber(vm, "b"), 2.0);
    EXPECT_EQ(globalNumber(vm, "c"), 7.0);
    EXPECT_EQ(globalNumber(vm, "d"), 3.0);
    EXPECT_TRUE(globalBool(vm, "e"));
}

// Lua is built as C++ and catches every exception with catch (...): an engine call that threw used to come back as an error with no
// message (water.river on a phone, G401). Now the exception's text is the Lua error.
TEST(ScriptVM, ACppExceptionInAnEngineCallBecomesALuaErrorWithItsText) {
    ScriptVM vm;
    vm.registerFunction("test", "boom", [](lua_State*) -> int { throw std::runtime_error("pipeline: no such shader"); });
    ASSERT_TRUE(vm.runString(R"(ok, msg = pcall(test.boom) after = 1)"));
    EXPECT_FALSE(globalBool(vm, "ok"));
    EXPECT_NE(globalString(vm, "msg").find("pipeline: no such shader"), std::string::npos);
    EXPECT_EQ(globalNumber(vm, "after"), 1.0);
}

// khy::luaError (khy/LuaAux.h): printf formats Lua's own formatter lacks,
// the script's place first like luaL_error, and no length limit.
TEST(ScriptVM, LuaErrorTakesPrintfFormatsAndAnyLength) {
    ScriptVM vm;
    vm.registerFunction("test", "range", [](lua_State* L) -> int { khy::luaError(L, "test.range: a number from 0 to %g, got %.1f", 15.0, 20.5); });
    const std::string longName(3000, 'x');
    vm.registerFunction("test", "long", [&longName](lua_State* L) -> int { khy::luaError(L, "%s: the end", longName.c_str()); });
    EXPECT_FALSE(vm.runString("\ntest.range()", "games/x/range.lua"));
    ASSERT_FALSE(vm.errors().empty());
    EXPECT_EQ(vm.errors().back().message.rfind("games/x/range.lua:2: test.range: a number from 0 to 15, got 20.5", 0), 0u) << vm.errors().back().message;
    EXPECT_FALSE(vm.runString("test.long()", "long.lua"));
    EXPECT_NE(vm.errors().back().message.find(longName + ": the end"), std::string::npos) << "not cut short";
}

TEST(ScriptVM, PrintGoesToTheSinkWithTheSource) {
    ScriptVM vm;
    std::string src, text;
    vm.printSink = [&](const std::string& s, const std::string& t) { src = s; text = t; };
    ASSERT_TRUE(vm.runString("print('hello', 42, Vec(1,2,3))", "greeter.lua"));
    EXPECT_EQ(src, "greeter.lua");
    EXPECT_EQ(text, "hello\t42\tVec(1.000, 2.000, 3.000)");
}

TEST(ScriptVM, HookRegisteredFromATimerBelongsToItsScript) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString(R"(timer.Simple(0, function() hook.Add("Think", "late", function() end) end))", "a.lua"));
    vm.updateTimers(1.0);
    EXPECT_EQ(vm.hookCount("Think"), 1u);
    vm.unload("a.lua");
    EXPECT_EQ(vm.hookCount("Think"), 0u);
}

TEST(ScriptVM, EachScriptHasItsOwnGlobals) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString("score = 10; function helper() return 1 end", "a.lua"));
    ASSERT_TRUE(vm.runString("seen = score; hasHelper = helper ~= nil; score = 99", "b.lua"));
    EXPECT_TRUE(globalBool(vm, "seen", "b.lua") == false); // nil
    EXPECT_FALSE(globalBool(vm, "hasHelper", "b.lua"));
    EXPECT_EQ(globalNumber(vm, "score", "a.lua"), 10.0); // b's write stayed in b
    // _G is the script's own table too.
    ASSERT_TRUE(vm.runString("_G.viaG = 5", "a.lua"));
    EXPECT_EQ(globalNumber(vm, "viaG", "a.lua"), 5.0);
    EXPECT_TRUE(isNil(vm, "viaG"));
}

TEST(ScriptVM, ScriptsShareOnPurposeThroughSharedAndHooks) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString(R"(
        shared.best = 42
        hook.Add("AskScore", "a", function() return 7 end)
    )", "a.lua"));
    ASSERT_TRUE(vm.runString("best = shared.best; asked = hook.Run('AskScore')", "b.lua"));
    EXPECT_EQ(globalNumber(vm, "best", "b.lua"), 42.0);
    EXPECT_EQ(globalNumber(vm, "asked", "b.lua"), 7.0);
}

TEST(ScriptVM, EngineTablesAreReadOnlyForScripts) {
    ScriptVM vm;
    vm.registerFunction("physics", "count", [](lua_State* L) { lua_pushinteger(L, 3); return 1; });
    // Each of these would break every other script if it worked.
    EXPECT_FALSE(vm.runString("physics.count = function() return 0 end", "evil1.lua"));
    EXPECT_FALSE(vm.runString("hook.Add = nil", "evil2.lua"));
    EXPECT_FALSE(vm.runString("string.upper = string.lower", "evil3.lua"));
    EXPECT_FALSE(vm.runString("setmetatable(physics, {})", "evil4.lua"));
    EXPECT_FALSE(vm.runString("getmetatable(Vec(0,0,0)).__add = nil", "evil5.lua"));
    EXPECT_FALSE(vm.runString("getmetatable('').__index = {}", "evil6.lua"));
    ASSERT_TRUE(vm.runString(R"(
        n = physics.count()
        up = ("abc"):upper()
        v = Vec(1, 2, 3) + Vec(1, 1, 1)
        sum = v.x + v.y + v.z
        local k = 0
        for name in pairs(physics) do k = k + 1 end
        fields = k
    )", "good.lua"));
    EXPECT_EQ(globalNumber(vm, "n", "good.lua"), 3.0);
    EXPECT_EQ(globalString(vm, "up", "good.lua"), "ABC");
    EXPECT_EQ(globalNumber(vm, "sum", "good.lua"), 9.0);
    EXPECT_EQ(globalNumber(vm, "fields", "good.lua"), 1.0); // pairs sees through the read-only view
    ASSERT_GE(vm.errors().size(), 6u);
    EXPECT_NE(vm.errors()[0].message.find("read-only"), std::string::npos) << vm.errors()[0].message;
}

TEST(ScriptVM, SharedGlobalsModeStillAvailable) {
    ScriptVM::Limits lim;
    lim.isolateScripts = false;
    ScriptVM vm(lim);
    ASSERT_TRUE(vm.runString("score = 10", "a.lua"));
    ASSERT_TRUE(vm.runString("seen = score", "b.lua"));
    EXPECT_EQ(globalNumber(vm, "seen", "b.lua"), 10.0);
    lua_getglobal(vm.state(), "seen");
    EXPECT_EQ(lua_tonumber(vm.state(), -1), 10.0);
    lua_pop(vm.state(), 1);
}

TEST(ScriptVM, RunawayInsidePcallIsHardStoppedAndUnloaded) {
    ScriptVM::Limits lim;
    lim.instructionsPerCall = 1'000'000;
    ScriptVM vm(lim);
    std::vector<std::string> stopped, unloaded;
    vm.onStopped = [&](const std::string& s) { stopped.push_back(s); };
    vm.onUnload = [&](const std::string& s) { unloaded.push_back(s); };
    ASSERT_TRUE(vm.runString(R"(
        hook.Add("Think", "spin", function()
            while true do pcall(function() while true do end end) end
        end)
    )", "stubborn.lua"));
    ASSERT_TRUE(vm.runString(R"(ticks = 0 hook.Add("Think", "count", function() ticks = ticks + 1 end))", "fine.lua"));
    vm.callHook("Think", 0.016); // stubborn.lua runs first and never returns
    ASSERT_EQ(stopped.size(), 1u);
    EXPECT_EQ(stopped[0], "stubborn.lua");
    EXPECT_EQ(unloaded, std::vector<std::string>{"stubborn.lua"});
    EXPECT_EQ(vm.hookCount("Think"), 1u); // its hook is gone, fine.lua's stays
    ASSERT_EQ(vm.stoppedScripts().size(), 1u);
    EXPECT_NE(vm.errors().back().message.find("was stopped"), std::string::npos) << vm.errors().back().message;
    vm.callHook("Think", 0.016);
    EXPECT_EQ(globalNumber(vm, "ticks", "fine.lua"), 1.0);
    EXPECT_EQ(vm.currentSource(), "");
}

TEST(ScriptVM, RunawayTimerAndLoadAreStoppedToo) {
    ScriptVM::Limits lim;
    lim.instructionsPerCall = 1'000'000;
    ScriptVM vm(lim);
    ASSERT_TRUE(vm.runString("timer.Simple(0, function() while true do pcall(error) end end)", "t.lua"));
    vm.updateTimers(1.0);
    ASSERT_EQ(vm.stoppedScripts().size(), 1u);
    EXPECT_EQ(vm.stoppedScripts()[0], "t.lua");
    EXPECT_FALSE(vm.runString("while true do pcall(function() end) end", "load.lua"));
    EXPECT_EQ(vm.stoppedScripts().size(), 2u);
    // A script with its own coroutines: stopped all the same.
    EXPECT_FALSE(vm.runString("local co = coroutine.wrap(function() while true do end end) while true do pcall(co) end", "co.lua"));
    EXPECT_EQ(vm.stoppedScripts().size(), 3u);
    EXPECT_TRUE(vm.runString("ok = 1"));
}

TEST(ScriptVM, YieldOutsideACoroutineIsAnError) {
    ScriptVM vm;
    EXPECT_FALSE(vm.runString("coroutine.yield()", "y.lua"));
    ASSERT_FALSE(vm.errors().empty());
    EXPECT_NE(vm.errors().back().message.find("coroutine"), std::string::npos);
    EXPECT_TRUE(vm.stoppedScripts().empty());
    // Coroutines inside a script work normally.
    ASSERT_TRUE(vm.runString(R"(
        local gen = coroutine.wrap(function() for i = 1, 3 do coroutine.yield(i) end end)
        total = gen() + gen() + gen()
    )"));
    EXPECT_EQ(globalNumber(vm, "total"), 6.0);
}

TEST(ScriptVM, CpuTimeIsChargedToEachScript) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString(R"(hook.Add("Think", "busy", function() local x = 0 for i = 1, 200000 do x = x + i end end))", "busy.lua"));
    ASSERT_TRUE(vm.runString(R"(hook.Add("Think", "idle", function() end))", "idle.lua"));
    for (int i = 0; i < 5; ++i) vm.callHook("Think", 0.016);
    EXPECT_GT(vm.cpuSeconds("busy.lua"), 0.0);
    EXPECT_GT(vm.cpuSeconds("busy.lua"), vm.cpuSeconds("idle.lua"));
    EXPECT_EQ(vm.cpuSeconds("never.lua"), 0.0);
}

TEST(ScriptVM, CallbacksKeptByRefRunAsTheirScript) {
    ScriptVM vm;
    int saved = 0;
    vm.registerFunction("test", "keep", [&](lua_State* L) { saved = vm.ref(L, 1); return 0; });
    ASSERT_TRUE(vm.runString("test.keep(function(a, b) got = a + b; error('oops') end)", "cb.lua"));
    ASSERT_GT(saved, 0);
    EXPECT_FALSE(vm.callRef(saved, "cb.lua", [](lua_State* L) { lua_pushnumber(L, 2); lua_pushnumber(L, 3); return 2; }));
    EXPECT_EQ(globalNumber(vm, "got", "cb.lua"), 5.0);
    ASSERT_FALSE(vm.errors().empty());
    EXPECT_EQ(vm.errors().back().source, "cb.lua");
    EXPECT_NE(vm.errors().back().message.find("oops"), std::string::npos);
    vm.unref(saved);
    EXPECT_FALSE(vm.callRef(saved, "cb.lua"));
    EXPECT_FALSE(vm.callRef(0, "cb.lua"));
}

TEST(ScriptVM, ValuesRoundTripAsBytes) {
    ScriptVM vm;
    lua_State* L = vm.state();
    ASSERT_TRUE(vm.runString(R"(msg = { name = "Kees", score = 12, ratio = 0.5, ok = true, list = { 1, 2, "three" }, nested = { deep = { x = -1 } } })"));
    vm.pushEnv("console");
    lua_getfield(L, -1, "msg");
    std::string bytes, err;
    ASSERT_TRUE(ScriptVM::encodeValue(L, -1, bytes, err)) << err;
    lua_pop(L, 2);
    ASSERT_TRUE(ScriptVM::decodeValue(L, bytes, err)) << err;
    vm.pushEnv("console");
    lua_pushvalue(L, -2);
    lua_setfield(L, -2, "back");
    lua_pop(L, 2);
    ASSERT_TRUE(vm.runString(R"(
        same = back.name == "Kees" and back.score == 12 and math.type(back.score) == "integer" and back.ratio == 0.5
           and back.ok == true and #back.list == 3 and back.list[3] == "three" and back.nested.deep.x == -1
    )"));
    EXPECT_TRUE(globalBool(vm, "same"));
    for (const char* v : {"nil", "false", "42", "'text'", "{}"}) {
        ASSERT_TRUE(vm.runString(std::string("v = ") + v));
        vm.pushEnv("console");
        lua_getfield(L, -1, "v");
        EXPECT_TRUE(ScriptVM::encodeValue(L, -1, bytes, err)) << v << ": " << err;
        lua_pop(L, 2);
        EXPECT_TRUE(ScriptVM::decodeValue(L, bytes, err)) << v << ": " << err;
        lua_pop(L, 1);
    }
}

TEST(ScriptVM, UnsendableValuesAndBadBytesAreRefused) {
    ScriptVM vm;
    lua_State* L = vm.state();
    std::string bytes, err;
    auto encodeGlobal = [&](const char* code) {
        EXPECT_TRUE(vm.runString(code));
        vm.pushEnv("console");
        lua_getfield(L, -1, "v");
        const bool ok = ScriptVM::encodeValue(L, -1, bytes, err, 256);
        lua_pop(L, 2);
        return ok;
    };
    EXPECT_FALSE(encodeGlobal("v = { f = print }"));
    EXPECT_NE(err.find("function"), std::string::npos) << err;
    EXPECT_FALSE(encodeGlobal("v = {} v.self = v"));
    EXPECT_NE(err.find("deep"), std::string::npos) << err;
    EXPECT_FALSE(encodeGlobal("v = string.rep('x', 1000)"));
    EXPECT_NE(err.find("too big"), std::string::npos) << err;
    const int top = lua_gettop(L);
    // Bytes off the network: anything may arrive.
    for (const std::string& bad : {std::string(), std::string("\x09"), std::string("\x05\xff\xff\xff\x7f" "abc"),
                                  std::string("\x06\x01\x00\x00\x00", 5), std::string("\x06\x01\x00\x00\x00\x00\x01", 7),
                                  std::string("\x01\x01", 2), std::string("\x03\x00", 2)}) {
        EXPECT_FALSE(ScriptVM::decodeValue(L, bad, err)) << "accepted " << bad.size() << " bad bytes";
        EXPECT_EQ(lua_gettop(L), top); // nothing left behind
    }
    // Deep nesting in the bytes is refused too, without recursing forever.
    std::string deep;
    for (int i = 0; i < 100; ++i) deep += std::string("\x06\x01\x00\x00\x00\x04", 6) + std::string(8, '\0');
    EXPECT_FALSE(ScriptVM::decodeValue(L, deep, err));
    EXPECT_EQ(lua_gettop(L), top);
}

TEST(ScriptModule, ServerScriptsRunOnlyWhereThePhysicsIsTheTruth) {
    EXPECT_TRUE(ScriptModule::runsHere("scripts/sv_rules.lua", true));
    EXPECT_FALSE(ScriptModule::runsHere("scripts/sv_rules.lua", false));
    EXPECT_TRUE(ScriptModule::runsHere("scripts/cl_hud.lua", false));
    EXPECT_TRUE(ScriptModule::runsHere("scripts/sh_shared.lua", false));
    EXPECT_TRUE(ScriptModule::runsHere("scripts/toys.lua", false));
    EXPECT_TRUE(ScriptModule::runsHere("C:/game/scripts/sv_rules.lua", true));
    EXPECT_TRUE(ScriptModule::runsHere("scripts/sv_folder/rules.lua", false)); // the file name decides, not the folder
}

// ---------------------------------------------------------------- net.call (khy/ScriptCalls.h)

TEST(ScriptCalls, AGameAnswersItsOwnCallsOnTheNextUpdate) {
    // Offline or hosting: the same script works as it would online.
    ScriptVM vm;
    int undone = 0;
    ScriptCalls calls(vm, ScriptCalls::Link{
        [] { return true; }, {}, {}, [] { return 0; },
        [&](const std::function<bool()>& run) {
            const bool ok = run();
            undone += !ok;
            return ok;
        },
    });
    calls.bind();
    ASSERT_TRUE(vm.runString(R"(
        net.handle("double", function(n, from) if n < 0 then return nil, "negative" end return n * 2, from end)
    )", "sv_rules"));
    ASSERT_TRUE(vm.runString(R"(
        net.call("double", 21, function(ok, v) answer = v end)
        net.call("double", -1, function(ok, why) refused = why end)
        sent = net.call("double", 1)
        early = answer
    )"));
    EXPECT_TRUE(globalBool(vm, "sent"));
    EXPECT_EQ(globalString(vm, "early"), ""); // not yet: answers come on update
    calls.update(1.0);
    EXPECT_EQ(globalNumber(vm, "answer"), 42);
    EXPECT_EQ(globalString(vm, "refused"), "negative");
    EXPECT_EQ(undone, 1);
    EXPECT_EQ(calls.waiting(), 0u);

    // The handler's script unloaded: nobody answers any more.
    vm.onUnload = [&](const std::string& source) { calls.release(source); };
    vm.unload("sv_rules");
    EXPECT_EQ(calls.handlers(), 0u);
    ASSERT_TRUE(vm.runString(R"(net.call("double", 1, function(ok, why) gone = why end))"));
    calls.update(2.0);
    EXPECT_EQ(globalString(vm, "gone"), "no handler for 'double' on the server");
}

TEST(ScriptCalls, UnansweredCallsTimeOut) {
    ScriptVM vm;
    std::vector<std::vector<uint8_t>> sent;
    ScriptCalls calls(vm, ScriptCalls::Link{
        [] { return false; },
        [&](const std::vector<uint8_t>& bytes) { sent.push_back(bytes); return true; },
        {}, [] { return 1; }, {},
    });
    calls.bind();
    calls.update(100.0);
    ASSERT_TRUE(vm.runString(R"(net.call("slow", { x = 1 }, function(ok, why) late = why end))"));
    ASSERT_EQ(sent.size(), 1u);
    const auto call = ScriptCalls::decodeCall(sent[0]);
    KHY_ASSERT_HAS_VALUE(call);
    EXPECT_EQ(call->name, "slow");
    calls.update(100.0 + calls.timeoutSeconds - 0.5);
    EXPECT_EQ(calls.waiting(), 1u);
    calls.update(100.0 + calls.timeoutSeconds + 0.5);
    EXPECT_EQ(globalString(vm, "late"), "no answer from the server");
    // An answer after that is ignored.
    calls.replyReceived(ScriptCalls::encodeReply({ call->id, ScriptCalls::Status::Ok, ScriptVM::encodeString("hi") }));
    calls.update(200.0);
    EXPECT_EQ(globalString(vm, "late"), "no answer from the server");
    // Bad arguments are the script's error, as with net.send.
    EXPECT_FALSE(vm.runString("net.call('', 1)"));
    EXPECT_FALSE(vm.runString("net.call('x', function() end)"));
    EXPECT_FALSE(vm.runString("net.call('x', string.rep('a', 600))"));
}

// ---------------------------------------------------------------- net.table / net.watch (khy/ScriptTables.h)

TEST(ScriptTables, AloneTheSameScriptsWork) {
    // Offline or hosting, the tables are here and watching them is local.
    ScriptVM vm;
    ScriptTables tables(vm, ScriptTables::Link{ [] { return true; }, [] { return false; }, {}, {} });
    tables.bind();
    vm.onUnload = [&](const std::string& source) { tables.release(source); };
    const std::string rules = R"(
        local t = net.table("scores")
        t:set("kees", { team = "red", points = 3 })
        t:set("ann", { team = "blue", points = 1 })
        t:set(7, { team = "red", points = 7.0 })
    )";
    ASSERT_TRUE(vm.runString(rules, "sv_rules"));
    ASSERT_TRUE(vm.runString(R"(
        log = {}
        red = net.watch("scores", { team = "red" }, function(event, key, row)
            log[#log + 1] = event .. " " .. tostring(key) .. (row and (" " .. row.points) or "")
        end)
    )"));
    tables.update();
    ASSERT_TRUE(vm.runString("n, ready, seven = #log, red:ready(), red:get(7).points"));
    EXPECT_EQ(globalNumber(vm, "n"), 3); // two reds and ready
    EXPECT_TRUE(globalBool(vm, "ready"));
    EXPECT_EQ(globalNumber(vm, "seven"), 7);
    // Filter values match however the number was written (7 and 7.0).
    ASSERT_TRUE(vm.runString("sevens = net.watch('scores', { points = 7 }) "));
    tables.update();
    ASSERT_TRUE(vm.runString("nsev = sevens:count()"));
    EXPECT_EQ(globalNumber(vm, "nsev"), 1);

    // Reloading the rules empties and refills the table: watchers see
    // only what's different.
    ASSERT_TRUE(vm.runString("log = {}"));
    ASSERT_TRUE(vm.reloadString(R"(
        local t = net.table("scores")
        t:set("kees", { team = "red", points = 4 })
        t:set(7, { team = "red", points = 7.0 })
    )", "sv_rules"));
    tables.update();
    ASSERT_TRUE(vm.runString("n, first = #log, log[1]"));
    EXPECT_EQ(globalNumber(vm, "n"), 1);
    EXPECT_EQ(globalString(vm, "first"), "update kees 4");

    // Bad use says so.
    EXPECT_FALSE(vm.runString("net.table('scores'):set({}, 1)"));
    EXPECT_FALSE(vm.runString("net.table('scores'):set(1, string.rep('x', 500))"));
    EXPECT_FALSE(vm.runString("net.watch('scores', { a = {} })"));
    ASSERT_TRUE(vm.runString("red:stop()"));
    EXPECT_FALSE(vm.runString("red:count()"));
}

// ---------------------------------------------------------------- store.* (khy/ScriptStore.h)

TEST(ScriptStore, SavesLoadsCountsAndLists) {
    ScriptVM vm;
    ScriptStore store("memory:", "My Game!");
    EXPECT_EQ(store.collection(), "lua.my_game_");
    store.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        ok = store.save("best", 120)
        store.save("player.kees", { level = 3, items = { "sword", "map" }, brave = true })
        store.save("player.ann", { level = 1 })
        best = store.load("best", 0)
        missing = store.load("nothing here", "default")
        kees = store.load("player.kees")
        level, item2, brave = kees.level, kees.items[2], kees.brave
        coins = store.add("coins", 5)
        coins = store.add("coins")
        half = store.add("half", 0.5)
        keys = store.keys("player.")
        nkeys, first = #keys, keys[1]
        store.remove("best")
        gone = store.load("best", -1)
        store.save("player.ann", nil) -- saving nothing removes it
        after = #store.keys("player.")
    )")) << (vm.errors().empty() ? "" : vm.errors().back().message);
    EXPECT_TRUE(globalBool(vm, "ok"));
    EXPECT_EQ(globalNumber(vm, "best"), 120);
    EXPECT_EQ(globalString(vm, "missing"), "default");
    EXPECT_EQ(globalNumber(vm, "level"), 3);
    EXPECT_EQ(globalString(vm, "item2"), "map");
    EXPECT_TRUE(globalBool(vm, "brave"));
    EXPECT_EQ(globalNumber(vm, "coins"), 6);
    EXPECT_EQ(globalNumber(vm, "half"), 0.5);
    EXPECT_EQ(globalNumber(vm, "nkeys"), 2);
    EXPECT_EQ(globalString(vm, "first"), "player.ann"); // in key order
    EXPECT_EQ(globalNumber(vm, "gone"), -1);
    EXPECT_EQ(globalNumber(vm, "after"), 1);
    // Whole numbers stay whole.
    ASSERT_TRUE(vm.runString("t = math.type(store.load('coins'))"));
    EXPECT_EQ(globalString(vm, "t"), "integer");
}

TEST(ScriptStore, GamesCantSeeEachOthersSaves) {
    auto shared = khy::storage::openStore("memory:");
    ASSERT_TRUE(shared);
    ScriptVM a, b;
    ScriptStore sa(*shared, "racer"), sb(*shared, "farm");
    sa.bind(a);
    sb.bind(b);
    ASSERT_TRUE(a.runString("store.save('best', 10)"));
    ASSERT_TRUE(b.runString("v = store.load('best', 'none') n = #store.keys()"));
    EXPECT_EQ(globalString(b, "v"), "none");
    EXPECT_EQ(globalNumber(b, "n"), 0);
    EXPECT_TRUE(shared->get("lua.racer", "best").has_value());
}

TEST(ScriptStore, MistakesAreScriptErrorsNotCrashes) {
    ScriptVM vm;
    ScriptStore store("memory:", "g");
    store.bind(vm);
    EXPECT_FALSE(vm.runString("store.save('f', print)"));      // functions can't be saved
    EXPECT_FALSE(vm.runString("store.save('', 1)"));           // a name is needed
    EXPECT_FALSE(vm.runString("store.save('t', 'x') store.add('t', 1)")); // not a number
    EXPECT_FALSE(vm.runString("store.add('n', 'lots')"));
    EXPECT_EQ(vm.errors().size(), 4u);
    // A save that can't be opened says where and why, on first use.
    ScriptVM vm2;
    ScriptStore nowhere("ftp://nowhere", "g");
    nowhere.bind(vm2);
    EXPECT_FALSE(vm2.runString("store.load('x')"));
    ASSERT_FALSE(vm2.errors().empty());
    EXPECT_NE(vm2.errors().back().message.find("can't open the save"), std::string::npos) << vm2.errors().back().message;
}

TEST(ScriptStore, KeepsSavesInAFileAcrossRuns) {
    const std::string path = (khy_test::tempRoot() / "khy_script_store.db").string();
    for (const char* ext : { "", "-wal", "-shm" }) std::filesystem::remove(path + ext);
    {
        ScriptVM vm;
        ScriptStore store("sqlite:" + path, "g");
        store.bind(vm);
        ASSERT_TRUE(vm.runString("store.save('built', { {x = 1, y = 2}, {x = 3, y = 4} })"));
    }
    ScriptVM vm;
    ScriptStore store("sqlite:" + path, "g");
    store.bind(vm);
    ASSERT_TRUE(vm.runString("b = store.load('built') n, y = #b, b[2].y"));
    EXPECT_EQ(globalNumber(vm, "n"), 2);
    EXPECT_EQ(globalNumber(vm, "y"), 4);
}

// An installed game started where it can't write (n77: walk_demo's store.add): a relative save goes to the user's data.
TEST(ScriptStore, ARelativeSaveThatCantBeMadeHereGoesToTheUsersData) {
    const std::filesystem::path blocker = std::filesystem::current_path() / "khy_test_store_blocker";
    std::filesystem::remove_all(blocker);
    std::ofstream(blocker) << "a file where the save's folder would go";
    const std::filesystem::path moved = std::filesystem::path(khy::userDataFolder("scripts")) / "khy_test_store_blocker";
    std::filesystem::remove_all(moved);
    {
        ScriptVM vm;
        ScriptStore store("sqlite:khy_test_store_blocker/scripts.db", "g");
        store.bind(vm);
        ASSERT_TRUE(vm.runString("store.add('visits', 1)")) << (vm.errors().empty() ? "" : vm.errors().back().message);
        EXPECT_NE(store.url().find("khy_test_store_blocker/scripts.db"), std::string::npos);
        EXPECT_NE(store.url(), "sqlite:khy_test_store_blocker/scripts.db");
    }
    EXPECT_TRUE(std::filesystem::exists(moved / "scripts.db"));
    std::error_code ec;
    std::filesystem::remove(blocker, ec);
    std::filesystem::remove_all(moved, ec);
}

// ---------------------------------------------------------------- saves.* (khy/SaveSlots.h, ENG-F53)

TEST(ScriptSaves, WritesReadsListsAndRemoves) {
    ScriptVM vm;
    ScriptStore store("memory:", "rpg");
    store.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
        ok = saves.write("slot 1", { level = 3, items = { "sword" } }, { title = "The docks", playtime = 3725.5 })
        saves.write(2, { level = 1 })                 -- a number is the slot "2"
        data, info = saves.read("slot 1")
        level, item, title, play, version, bytes = data.level, data.items[1], info.title, info.playtime, info.version, info.bytes
        timeType = math.type(info.time)
        n = #saves.list()
        two = saves.exists("2")
        saves.remove("2")
        gone, why = saves.read("2")
        after = #saves.list()
        still = store.load("anything", "keys and slots don't mix") -- store.* is a separate space
    )")) << (vm.errors().empty() ? "" : vm.errors().back().message);
    EXPECT_TRUE(globalBool(vm, "ok"));
    EXPECT_EQ(globalNumber(vm, "level"), 3);
    EXPECT_EQ(globalString(vm, "item"), "sword");
    EXPECT_EQ(globalString(vm, "title"), "The docks");
    EXPECT_EQ(globalNumber(vm, "play"), 3725.5);
    EXPECT_EQ(globalNumber(vm, "version"), 1);
    EXPECT_GT(globalNumber(vm, "bytes"), 0);
    EXPECT_EQ(globalString(vm, "timeType"), "integer");
    EXPECT_EQ(globalNumber(vm, "n"), 2);
    EXPECT_TRUE(globalBool(vm, "two"));
    EXPECT_NE(globalString(vm, "why").find("nothing is saved in '2'"), std::string::npos);
    EXPECT_EQ(globalNumber(vm, "after"), 1);
    EXPECT_EQ(store.saveSlots()->collection(), "saves.rpg");
}

TEST(ScriptSaves, MigratesOldSavesAndRefusesNewerOnes) {
    auto shared = khy::storage::openStore("memory:");
    ASSERT_TRUE(shared);
    {
        ScriptVM v1; // the game as it shipped: version 1 saves `health`
        ScriptStore s(*shared, "rpg");
        s.bind(v1);
        ASSERT_TRUE(v1.runString("saves.write('slot 1', { health = 80, gold = 5 })"));
    }
    ScriptVM v3; // two updates later
    ScriptStore s(*shared, "rpg");
    s.bind(v3);
    ASSERT_TRUE(v3.runString(R"(
        saves.version(3)
        saves.migrate(1, function(d) d.hp = d.health d.health = nil end)      -- changes the table in place
        saves.migrate(2, function(d) return { hp = d.hp, purse = { gold = d.gold } } end) -- or returns new data
        d, info = saves.read("slot 1")
        hp, gold, oldHealth, savedAs = d.hp, d.purse.gold, d.health, info.version
        saves.write("slot 1", d)
        _, info2 = saves.read("slot 1")
        now = info2.version
    )")) << (v3.errors().empty() ? "" : v3.errors().back().message);
    EXPECT_EQ(globalNumber(v3, "hp"), 80);
    EXPECT_EQ(globalNumber(v3, "gold"), 5);
    EXPECT_EQ(globalString(v3, "oldHealth"), "");
    EXPECT_EQ(globalNumber(v3, "savedAs"), 1); // info says what was on disk
    EXPECT_EQ(globalNumber(v3, "now"), 3);

    // The old game can't read the new save, and says why instead of reading it wrong.
    ScriptVM old;
    ScriptStore so(*shared, "rpg");
    so.bind(old);
    ASSERT_TRUE(old.runString("d, why = saves.read('slot 1')"));
    EXPECT_NE(globalString(old, "why").find("newer version of the game (save version 3, this game 1)"), std::string::npos)
        << globalString(old, "why");
    // A missing step is named.
    ASSERT_TRUE(old.runString("saves.write('slot 2', { x = 1 }) saves.version(4) saves.migrate(1, function(d) end) d, why2 = saves.read('slot 2')"));
    EXPECT_NE(globalString(old, "why2").find("no saves.migrate(2, ...)"), std::string::npos) << globalString(old, "why2");
}

TEST(ScriptSaves, MistakesAreScriptErrors) {
    ScriptVM vm;
    ScriptStore store("memory:", "g");
    store.bind(vm);
    EXPECT_FALSE(vm.runString("saves.write('a/b', {})"));       // bad slot name
    EXPECT_FALSE(vm.runString("saves.write('a', print)"));      // functions can't be saved
    EXPECT_FALSE(vm.runString("saves.write('a')"));             // nothing to save
    EXPECT_FALSE(vm.runString("saves.write('a', {}, 'title')")); // options are a table
    EXPECT_FALSE(vm.runString("saves.version(0)"));
    EXPECT_FALSE(vm.runString("saves.migrate(1, 'nope')"));
    EXPECT_FALSE(vm.runString("saves.version(2) saves.migrate(1, function(d) error('broken step') end) saves.write('b', {}) "
                              "saves.version(1) saves.write('b', {}) saves.version(2) saves.read('b')"));
    EXPECT_NE(vm.errors().back().message.find("broken step"), std::string::npos) << vm.errors().back().message;
    EXPECT_EQ(vm.errors().size(), 7u);
}

// ENG-G18: fx.define takes an effect written as a Lua table; it reaches
// khy::ParticleLibrary as the JSON its YAML would be.
TEST(ScriptVM, TablesBecomeJson) {
    ScriptVM vm;
    lua_State* L = vm.state();
    ASSERT_EQ(luaL_dostring(L, R"(return {
        description = "a puff",
        layers = { { kind = "smoke", count = 12, up = true, colors = { { 0.5, 0.5, 0.5 } }, radius = { 0.1, 0.2 },
                     box = { x = 1, y = 0, z = 2 } } },
    })"), LUA_OK);
    const nlohmann::json j = ScriptVM::toJson(L, -1);
    lua_pop(L, 1);
    EXPECT_EQ(j["description"], "a puff");
    ASSERT_TRUE(j["layers"].is_array());
    const nlohmann::json& layer = j["layers"][0];
    EXPECT_EQ(layer["kind"], "smoke");
    EXPECT_EQ(layer["count"], 12);
    EXPECT_EQ(layer["up"], true);
    EXPECT_EQ(layer["colors"], nlohmann::json::parse("[[0.5, 0.5, 0.5]]"));
    EXPECT_EQ(layer["radius"], nlohmann::json::parse("[0.1, 0.2]"));
    EXPECT_EQ(layer["box"], nlohmann::json::parse("[1, 0, 2]")); // {x, y, z} and Vec(...) become [x, y, z]
    EXPECT_EQ(lua_gettop(L), 0);
}

// A game's data files (cb.data, the engine's data.load): JSON reaches Lua as tables, arrays from 1, "//" notes left out.
TEST(ScriptVM, JsonBecomesTables) {
    ScriptVM vm;
    lua_State* L = vm.state();
    ScriptVM::pushJson(L, nlohmann::json::parse(R"({"// what": "a note", "name": "crate", "every_s": 7, "rare": false,
        "tiers": [1, 2.5, "gold"], "deep": {"a": {"b": null}}})"));
    lua_setglobal(L, "d");
    EXPECT_TRUE(vm.runString(R"(
        assert(d["// what"] == nil)
        assert(d.name == "crate" and d.every_s == 7 and math.type(d.every_s) == "integer" and d.rare == false)
        assert(#d.tiers == 3 and d.tiers[1] == 1 and d.tiers[2] == 2.5 and d.tiers[3] == "gold")
        assert(type(d.deep.a) == "table" and d.deep.a.b == nil)
    )"));
    EXPECT_EQ(lua_gettop(L), 0);
    nlohmann::json deep = 1;
    for (int i = 0; i < 80; ++i) deep = nlohmann::json::array({ deep });
    ScriptVM::pushJson(L, deep); // past 64 levels: nil there, no stack overflow
    EXPECT_TRUE(lua_istable(L, -1));
    lua_pop(L, 1);
}

TEST(ScriptVM, TablesBecomeJsonEdgeCases) {
    ScriptVM vm;
    lua_State* L = vm.state();
    ASSERT_EQ(luaL_dostring(L, "return { 1, 2, n = 3 }"), LUA_OK); // mixed keys: an object
    nlohmann::json j = ScriptVM::toJson(L, -1);
    lua_pop(L, 1);
    EXPECT_TRUE(j.is_object());
    EXPECT_EQ(j["1"], 1);
    EXPECT_EQ(j["n"], 3);
    ASSERT_EQ(luaL_dostring(L, "return {}"), LUA_OK);
    j = ScriptVM::toJson(L, -1);
    lua_pop(L, 1);
    EXPECT_TRUE(j.is_object());
    EXPECT_TRUE(j.empty());
    ASSERT_EQ(luaL_dostring(L, "local t = {}; t.self = t; return t"), LUA_OK); // a cycle stops, it does not hang
    j = ScriptVM::toJson(L, -1);
    lua_pop(L, 1);
    EXPECT_TRUE(j["self"].is_null());
}

// docs/DETERMINISM.md: math.random comes from the engine's seed.
namespace {
std::string randomDraws(ScriptVM& vm, const char* code) {
    EXPECT_TRUE(vm.runString(std::string("draws = ''\n") + code));
    return globalString(vm, "draws");
}
constexpr const char* kTenDraws = "for i = 1, 10 do draws = draws .. math.random(1, 1000000) .. ',' end";
} // namespace

TEST(ScriptVM, MathRandomRepeatsForTheSameSeed) {
    ScriptVM::Limits lim;
    lim.randomSeed = 42;
    ScriptVM a(lim), b(lim);
    const std::string first = randomDraws(a, kTenDraws);
    EXPECT_EQ(first, randomDraws(b, kTenDraws));
    lim.randomSeed = 43;
    ScriptVM c(lim);
    EXPECT_NE(first, randomDraws(c, kTenDraws));
}

TEST(ScriptVM, RunsLua55) {
    ScriptVM vm;
    ASSERT_TRUE(vm.runString("version = _VERSION\n"
                             "global function sum(...parts)\n"
                             "    local <const> n = #parts\n"
                             "    local s = 0\n"
                             "    for i = 1, n do s = s + parts[i] end\n"
                             "    return s\n"
                             "end\n"
                             "global six = sum(1, 2, 3)\n"))
        << (vm.errors().empty() ? "" : vm.errors().back().message);
    EXPECT_EQ(globalString(vm, "version"), "Lua 5.5");
    EXPECT_EQ(globalNumber(vm, "six"), 6.0);
    // After a declaration, a name that was not declared is refused at load: a typo never runs.
    EXPECT_FALSE(vm.runString("global lives = 3\nlivs = 2", "typo.lua"));
    ASSERT_FALSE(vm.errors().empty());
    EXPECT_NE(vm.errors().back().message.find("'livs' not declared"), std::string::npos) << vm.errors().back().message;
    // The loop variable is read-only since 5.5: the script does not load.
    EXPECT_FALSE(vm.runString("for i = 1, 3 do i = i + 1 end", "loop.lua"));
    ASSERT_FALSE(vm.errors().empty());
    EXPECT_NE(vm.errors().back().message.find("const variable 'i'"), std::string::npos) << vm.errors().back().message;
    // `global` is still an ordinary name where it does not start a declaration.
    EXPECT_TRUE(vm.runString("local global = 5\nfive = global"));
    EXPECT_EQ(globalNumber(vm, "five"), 5.0);
}

TEST(ScriptVM, PairsOrderOverStringKeysRepeatsForTheSameSeed) {
    // Lua 5.5 takes the seed of its string hashing from the host: ours comes
    // from the engine seed, so the walk order is the same run after run.
    const char* code = "local t = {}\n"
                       "for i = 1, 40 do t['key_' .. i * 7919] = i end\n"
                       "draws = ''\n"
                       "for k in pairs(t) do draws = draws .. k .. ',' end";
    ScriptVM::Limits lim;
    lim.randomSeed = 42;
    ScriptVM a(lim), b(lim);
    ASSERT_TRUE(a.runString(code));
    ASSERT_TRUE(b.runString(code));
    const std::string first = globalString(a, "draws");
    EXPECT_FALSE(first.empty());
    EXPECT_EQ(first, globalString(b, "draws"));
}

TEST(ScriptVM, MathRandomFollowsTheSessionSeed) {
    setSessionSeed(1234);
    ScriptVM a, b;
    EXPECT_EQ(a.randomSeed(), deriveSeed(1234, "lua"));
    EXPECT_EQ(randomDraws(a, kTenDraws), randomDraws(b, kTenDraws));
    setSessionSeed(5678);
    ScriptVM c;
    EXPECT_NE(randomDraws(c, kTenDraws), randomDraws(a, kTenDraws));
}

TEST(ScriptVM, BareRandomseedStaysReproducible) {
    // Lua's own math.randomseed() takes the clock; ours takes the next seed
    // of the VM's series: different from before, the same in every run.
    ScriptVM::Limits lim;
    lim.randomSeed = 7;
    ScriptVM a(lim), b(lim);
    const char* code = "math.randomseed()\nfor i = 1, 5 do draws = draws .. math.random(1, 1000000) .. ',' end";
    const std::string afterReseed = randomDraws(a, code);
    EXPECT_EQ(afterReseed, randomDraws(b, code));
    ScriptVM fresh(lim);
    EXPECT_NE(afterReseed, randomDraws(fresh, "for i = 1, 5 do draws = draws .. math.random(1, 1000000) .. ',' end"));
    // A second bare reseed moves on rather than repeating the first.
    EXPECT_NE(afterReseed, randomDraws(a, code));
}

TEST(ScriptVM, RandomseedWithNumbersWorksAsInLua) {
    ScriptVM a, b;
    const char* code = "math.randomseed(99)\nfor i = 1, 5 do draws = draws .. math.random(1, 1000000) .. ',' end";
    EXPECT_EQ(randomDraws(a, code), randomDraws(b, code));
    ASSERT_TRUE(a.runString("local x, y = math.randomseed(5, 6)\nseedsBack = (x == 5 and y == 6)"));
    EXPECT_TRUE(globalBool(a, "seedsBack"));
}

// Hook calls reuse their coroutines and walk the hook list without copying it
// (docs/OPTIMIZATION.md #55). What scripts see must not change: a hook added
// or removed while the hooks run takes effect from the next run, a call made
// from inside a call gets its own coroutine, and a failed or stopped call
// leaves nothing behind for the next.
TEST(ScriptVM, HookCallsBehaveTheSameWithReusedCoroutines) {
    ScriptVM vm;
    int depth = 0, deepest = 0;
    vm.registerFunction("test", "inner", [&](lua_State*) {
        ++depth;
        deepest = std::max(deepest, depth);
        if (depth < 3) vm.callHook("Inner", depth);
        --depth;
        return 0;
    });
    ASSERT_TRUE(vm.runString(R"(
        log = ""
        hook.Add("Tick", "a", function()
            log = log .. "a"
            hook.Add("Tick", "late", function() log = log .. "L" end)
            hook.Remove("Tick", "b")
        end)
        hook.Add("Tick", "b", function() log = log .. "b" end)
        hook.Add("Tick", "boom", function(n) if n == 1 then error("once") end log = log .. "c" end)
        inner = 0
        hook.Add("Inner", "x", function(d) inner = inner + d test.inner() end)
        hook.Add("Ask", "first", function() return nil end)
        hook.Add("Ask", "second", function() return 42 end)
        hook.Add("Ask", "third", function() error("not reached") end)
    )", "same.lua"));
    vm.callHook("Tick", 1); // a, b (removed during the run, still runs), boom fails
    EXPECT_EQ(globalString(vm, "log", "same.lua"), "ab");
    vm.callHook("Tick", 2); // a, boom, then the hook added during the first run
    EXPECT_EQ(globalString(vm, "log", "same.lua"), "abacL");
    ASSERT_EQ(vm.errors().size(), 1u);
    EXPECT_NE(vm.errors()[0].message.find("once"), std::string::npos);

    vm.callHook("Inner", 0); // C++ -> Lua -> C++ -> Lua ... three deep
    EXPECT_EQ(deepest, 3);
    EXPECT_EQ(globalNumber(vm, "inner", "same.lua"), 0.0 + 1.0 + 2.0);

    // The first hook that returns something answers; the rest don't run.
    ASSERT_TRUE(vm.runString("answer = hook.Run('Ask')", "same.lua"));
    EXPECT_EQ(globalNumber(vm, "answer", "same.lua"), 42.0);
    EXPECT_EQ(vm.errors().size(), 1u);

    // Many calls: the same few coroutines, no garbage from the calls themselves.
    lua_gc(vm.state(), LUA_GCCOLLECT);
    const int before = lua_gc(vm.state(), LUA_GCCOUNT);
    for (int i = 0; i < 20000; ++i) vm.callHook("Ask");
    const int after = lua_gc(vm.state(), LUA_GCCOUNT);
    EXPECT_LT(after - before, 64) << "KB grown over 20000 calls";
    EXPECT_EQ(lua_gettop(vm.state()), 0);
    EXPECT_EQ(vm.currentSource(), "");
}

TEST(ScriptOptions, KhyOptionReadsItsOwnVariableOnly) {
    khy::ScriptVM vm;
    khy::ScriptModule::bindOptions(vm);
    setEnv("KHY_OPTION_BIOME_PICK", "2");
    setEnv("KHY_OPTION_NOT_SET", "");
    const bool ok = vm.runString(R"(
        assert(khy.option("biome_pick") == "2")
        assert(khy.option("Biome_Pick") == "2")
        assert(khy.option("not_set") == nil)
        local fine, why = pcall(khy.option, "../etc")
        assert(not fine and tostring(why):find("letters, digits"), tostring(why))
    )", "options.lua");
    setEnv("KHY_OPTION_BIOME_PICK", "");
    if constexpr (khy::dev::kEnabled) {
        EXPECT_TRUE(ok) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    }
}

// Task 162e: a Lua zone is always timed (not only during a capture), so
// profile.modules lists it, and "last" orders by the latest frame: what made a
// long frame long (the world builder's HITCHES log).
TEST(ScriptProfile, LuaZonesAreTimedAndListedByTheLastFrame) {
    khy::ScriptVM vm;
    khy::ScriptModule::bindProfile(vm);
    ASSERT_TRUE(vm.runString(R"(
        profile.push("t162e slow")
        local x = 0
        for i = 1, 300000 do x = x + i % 7 end
        profile.pop()
        profile.push("t162e quick")
        profile.pop()
    )", "zones.lua")) << vm.errors().back().message;
    khy::Profiler::get().endFrame(16.0);
    const bool ok = vm.runString(R"(
        local list = profile.modules(64, "last")
        local slow, quick
        for i, m in ipairs(list) do
          if i > 1 then assert(list[i - 1].last >= m.last, "ordered by the last frame") end
          if m.name == "lua: t162e slow" then slow = m end
          if m.name == "lua: t162e quick" then quick = m end
        end
        assert(slow and slow.last > 0, "the slow zone is listed with its time")
        assert(not quick or quick.last <= slow.last)
        local fine, why = pcall(profile.modules, 4, "worst")
        assert(not fine and tostring(why):find("avg"), tostring(why))
    )", "zones_read.lua");
    EXPECT_TRUE(ok) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
}

// While a capture runs, every script's time is a zone "lua script: <file>" (which file a long Scripts.update frame was spent in).
TEST(ScriptProfile, ACaptureNamesEachScriptsTime) {
    khy::ScriptVM vm;
    khy::Profiler::CaptureOptions options;
    options.path = (khy_test::tempRoot() / "khy_script_zone_trace.json").string();
    std::string error;
    ASSERT_TRUE(khy::Profiler::get().startCapture(options, &error)) << error;
    ASSERT_TRUE(vm.runString(R"(
        hook.Add("Think", "zonetest", function()
          local x = 0
          for i = 1, 200000 do x = x + i % 7 end
        end)
    )", "zone_script.lua"));
    vm.callHook("Think", 0.016);
    khy::Profiler::get().endFrame(16.0);
    bool found = false;
    for (const auto& m : khy::Profiler::get().moduleStats(1000))
        if (m.name == "lua script: zone_script.lua") found = m.avgMs > 0.0;
    khy::Profiler::get().stopCapture(&error);
    EXPECT_TRUE(found);
}

namespace {
// Many short-lived tables: a vector made each time round, as scripts do every frame.
const char* kGarbageScript = R"(
    local keep = {}
    for i = 1, 200 do keep[i] = { i, i * 2, name = "n" .. i } end
    local sum = 0
    for n = 1, 200000 do
        local v = { x = n, y = n + 1, z = n + 2 }
        sum = sum + v.x + v.y + v.z + keep[(n % 200) + 1][1]
    end
    result = sum
)";
} // namespace

TEST(ScriptVMCollector, IncrementalByDefaultAndGenerationalWhenAsked) {
    khy::ScriptVM plain;
    EXPECT_EQ(plain.collector(), "incremental");
    khy::ScriptVM::Limits limits;
    limits.generationalGc = true;
    khy::ScriptVM gen(limits);
    EXPECT_EQ(gen.collector(), "generational");
    EXPECT_EQ(gen.collector(), "generational") << "reading the mode leaves it as it was";
}

namespace {
// setenv/unsetenv are POSIX; Windows has _putenv_s ("" removes it).
void setLuaGcEnv(const char* value) {
#if defined(_WIN32)
    _putenv_s("KHY_LUA_GC", value);
#else
    if (*value) setenv("KHY_LUA_GC", value, 1);
    else unsetenv("KHY_LUA_GC");
#endif
}
} // namespace

TEST(ScriptVMCollector, TheSwitchInTheEnvironmentWinsAndBothGiveTheSameAnswer) {
    double answer[2] = { 0.0, 0.0 };
    for (int mode = 0; mode < 2; ++mode) {
        khy::ScriptVM::Limits limits;
        limits.generationalGc = mode == 1;
        khy::ScriptVM vm(limits);
        ASSERT_TRUE(vm.runString(kGarbageScript, "garbage")) << (vm.errors().empty() ? "" : vm.errors().back().message);
        answer[mode] = globalNumber(vm, "result", "garbage");
    }
    EXPECT_GT(answer[0], 0.0);
    EXPECT_EQ(answer[0], answer[1]);
    if (!khy::dev::kEnabled) GTEST_SKIP() << "a shipping build has no developer switches";
    setLuaGcEnv("generational");
    khy::ScriptVM forced;
    EXPECT_EQ(forced.collector(), "generational");
    setLuaGcEnv("incremental");
    khy::ScriptVM::Limits wantsGen;
    wantsGen.generationalGc = true;
    khy::ScriptVM refused(wantsGen);
    EXPECT_EQ(refused.collector(), "incremental");
    setLuaGcEnv("");
}

// Not run by default: the garbage-heavy script in both modes (task 109). The PC perf sheet runs
//   khy_tests --gtest_also_run_disabled_tests --gtest_filter=ScriptVMCollector.DISABLED_PrintsTheTimeInBothModes
TEST(ScriptVMCollector, DISABLED_PrintsTheTimeInBothModes) {
    for (int mode = 0; mode < 2; ++mode) {
        double best = 1e30;
        for (int rep = 0; rep < 5; ++rep) {
            khy::ScriptVM::Limits limits;
            limits.generationalGc = mode == 1;
            khy::ScriptVM vm(limits);
            const auto start = std::chrono::steady_clock::now();
            vm.runString(kGarbageScript, "garbage");
            best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }
        std::printf("Lua garbage script, %s collector: best of 5 %.1f ms\n", mode ? "generational" : "incremental", best);
    }
}

// physics.box/ground options (khy/ScriptBodySpawn.h): a static box may reach the horizon (the worlds
// demo's ground round a 256 m terrain tile is 4 km wide, G266); a moving one stays at most 200 m.
TEST(ScriptVM, AStaticBoxMayBeGroundToTheHorizonAMovingOneStays200m) {
    ScriptVM vm;
    std::vector<script_net::BodySpawn> got;
    vm.registerFunction("test", "box", [&got](lua_State* L) {
        script_net::BodySpawn d;
        script_body::read(L, 1, script_body::Kind::Box, d);
        got.push_back(d);
        return 0;
    });
    ASSERT_TRUE(vm.runString("test.box{size = Vec(4000, 0.5, 4000), static = true}\n"
                             "test.box{size = Vec(4000, 0.5, 4000)}\n"
                             "test.box{size = Vec(30000, 1, 30000), static = true}",
                             "ground.lua"));
    ASSERT_EQ(got.size(), 3u);
    EXPECT_FLOAT_EQ(got[0].halfExtents.x, 2000.0f);
    EXPECT_FLOAT_EQ(got[0].halfExtents.z, 2000.0f);
    EXPECT_FLOAT_EQ(got[0].halfExtents.y, 0.25f);
    EXPECT_FLOAT_EQ(got[1].halfExtents.x, script_body::kMaxMovingHalfExtent);
    EXPECT_FLOAT_EQ(got[2].halfExtents.x, script_body::kMaxStaticHalfExtent);
    EXPECT_EQ(got[0].fadeGroup, 0u); // none given
}

// physics.box{fadeGroup} (G433c): the camera fade's group, a whole number, none below 0.
TEST(ScriptVM, FadeGroupsAreReadUpToTheFirstNonNumber) {
    ScriptVM vm;
    std::vector<std::vector<uint32_t>> got;
    vm.registerFunction("test", "groups", [&got](lua_State* L) {
        std::vector<uint32_t> g{ 99 }; // whatever was there goes
        script_body::readFadeGroups(L, 1, g);
        got.push_back(g);
        return 0;
    });
    ASSERT_TRUE(vm.runString("test.groups({18, 19, 3.0})\ntest.groups({5, 0, -2, 7, 'x', 9})\ntest.groups({})\ntest.groups(nil)", "house.lua"));
    ASSERT_EQ(got.size(), 4u);
    EXPECT_EQ(got[0], (std::vector<uint32_t>{ 18, 19, 3 }));
    EXPECT_EQ(got[1], (std::vector<uint32_t>{ 5, 7 })); // 0 and negatives left out, stops at 'x'
    EXPECT_TRUE(got[2].empty());
    EXPECT_TRUE(got[3].empty());
}

TEST(ScriptVM, ABoxReadsItsFadeGroup) {
    ScriptVM vm;
    std::vector<script_net::BodySpawn> got;
    vm.registerFunction("test", "box", [&got](lua_State* L) {
        script_net::BodySpawn d;
        script_body::read(L, 1, script_body::Kind::Box, d);
        got.push_back(d);
        return 0;
    });
    ASSERT_TRUE(vm.runString("test.box{fadeGroup = 37}\ntest.box{fadeGroup = -4}\ntest.box{}", "house.lua"));
    ASSERT_EQ(got.size(), 3u);
    EXPECT_EQ(got[0].fadeGroup, 37u);
    EXPECT_EQ(got[1].fadeGroup, 0u);
    EXPECT_EQ(got[2].fadeGroup, 0u);
}

// pairs() on an engine table gave the script the real table as its second value, so one line could change the engine's functions
// for every other script (code review R10).
TEST(ScriptVM, PairsDoesNotGiveTheRealEngineTableAway) {
    ScriptVM vm;
    vm.registerFunction("physics", "count", [](lua_State* L) { lua_pushinteger(L, 3); return 1; });
    vm.runString(R"(
        local _, t = pairs(physics)
        if t then t.count = function() return 0 end end
        for _, v in pairs({ pairs(hook) }) do
            if type(v) == 'table' then v.Add = nil end
        end
    )", "evil.lua");
    ASSERT_TRUE(vm.runString(R"(
        n = physics.count()
        add = hook.Add ~= nil and 1 or 0
        seen = 0
        for name, f in pairs(physics) do if name == 'count' and f() == 3 then seen = seen + 1 end end
    )", "good.lua"));
    EXPECT_EQ(globalNumber(vm, "n", "good.lua"), 3.0) << "another script changed physics.count";
    EXPECT_EQ(globalNumber(vm, "add", "good.lua"), 1.0) << "another script took hook.Add away";
    EXPECT_EQ(globalNumber(vm, "seen", "good.lua"), 1.0);
}
