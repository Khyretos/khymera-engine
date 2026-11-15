// wfc.* in Lua (kke/ScriptWfc.h, docs/WFC.md, task 162).
#include "kke/LuaAux.h"
#include "kke/ScriptVM.h"
#include "kke/ScriptWfc.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <chrono>
#include <thread>

using namespace kke;

namespace {

struct Fixture {
    ScriptVM vm;
    ScriptWfc wfc;
    Fixture() {
        wfc.bind(vm);
        vm.onUnload = [this](const std::string& source) { wfc.release(source); };
    }
    bool run(const std::string& code, const std::string& source = "console") { return vm.runString(code, source); }
    std::string str(const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return v;
    }
    std::string error() const { return vm.errors().empty() ? std::string() : vm.errors().back().message; }
};

// A small corridor kit in Lua: solid rock, a straight piece, a corner, a T and a crossing.
const char* kKit = R"(
kit = {
  { name = "rock", glyph = "#", weight = 6, sides = "w" },
  { name = "straight", glyph = "-", weight = 2, symmetry = "I", sides = {"f", "w", "f", "w"} },
  { name = "corner", glyph = "+", weight = 1, symmetry = "L", sides = {"f", "f", "w", "w"} },
  { name = "tee", glyph = "T", weight = 0.5, symmetry = "T", sides = {"f", "f", "f", "w"} },
  { name = "cross", glyph = "x", weight = 0.2, sides = "f" },
}
exits = { straight = {"+x", "-x"}, corner = {"+x", "+y"}, tee = {"+x", "+y", "-x"}, cross = {"+x", "-x", "+y", "-y"} }
)";

} // namespace

TEST(ScriptWfc, SolveGivesAMapAndThePieces) {
    Fixture f;
    ASSERT_TRUE(f.run(std::string(kKit) + R"(
      local r = wfc.solve{ tiles = kit, size = {12, 8}, seed = 3, border = "rock" }
      ok = tostring(r.ok)
      rows = #r.map
      first = r.map[1]
      cells = #r.tiles
      sample = r.pieces[1] .. " " .. r.yaw[1]
      local again = wfc.solve{ tiles = kit, size = {12, 8}, seed = 3, border = "rock" }
      same = tostring(table.concat(again.map, "/") == table.concat(r.map, "/"))
      ordered = #r.order
    )")) << f.error();
    EXPECT_EQ(f.str("ok"), "true");
    EXPECT_EQ(f.str("rows"), "8");
    EXPECT_EQ(f.str("first"), "############"); // the border is rock
    EXPECT_EQ(f.str("cells"), "96");
    EXPECT_EQ(f.str("sample"), "rock 0");
    EXPECT_EQ(f.str("same"), "true");
    EXPECT_EQ(f.str("ordered"), "96");
    EXPECT_EQ(f.wfc.recipes().size(), 2u); // the editor's view sees both runs
}

TEST(ScriptWfc, PathConnectsTheEndsThroughTheExits) {
    Fixture f;
    ASSERT_TRUE(f.run(std::string(kKit) + R"(
      local r = wfc.solve{ name = "cellar", tiles = kit, size = {14, 10}, seed = 8, border = "rock",
        path = { tiles = {"straight", "corner", "tee", "cross"}, ends = {{2, 2}, {13, 9}}, exits = exits } }
      ok = tostring(r.ok)
      a = r.pieces[2 + (2 - 1) * 14]
      b = r.pieces[13 + (9 - 1) * 14]
      map = table.concat(r.map, "\n")
    )")) << f.error();
    EXPECT_EQ(f.str("ok"), "true") << f.str("map");
    EXPECT_NE(f.str("a"), "rock");
    EXPECT_NE(f.str("b"), "rock");
    ASSERT_EQ(f.wfc.recipes().size(), 1u);
    EXPECT_EQ(f.wfc.recipes()[0].recipe.name, "cellar");
}

TEST(ScriptWfc, MapFixesCellsAndOverlapLearnsASample) {
    Fixture f;
    ASSERT_TRUE(f.run(std::string(kKit) + R"(
      local r = wfc.solve{ tiles = kit, size = {5, 3}, seed = 1, map = { "?????", "?-x-?", "?????" } }
      mid = r.map[2]:sub(2, 4)
      local o = wfc.solve{ sample = { "#####", "#...#", "#.#.#", "#...#", "#####" }, n = 2, size = {16, 10}, seed = 2,
                           map = { "#" } }
      ook = tostring(o.ok)
      corner = o.map[1]:sub(1, 1)
      width = #o.map[1]
    )")) << f.error();
    EXPECT_EQ(f.str("mid"), "-x-");
    EXPECT_EQ(f.str("ook"), "true");
    EXPECT_EQ(f.str("corner"), "#");
    EXPECT_EQ(f.str("width"), "16");
}

TEST(ScriptWfc, StartRunsOnAWorkerAndCallsBack) {
    Fixture f;
    ASSERT_TRUE(f.run(std::string(kKit) + R"(
      got = "no"
      job = wfc.start({ tiles = kit, size = {40, 40}, seed = 5 }, function(r) got = tostring(r.ok) .. " " .. #r.map end)
      polled = wfc.start{ tiles = kit, size = {10, 10}, seed = 6 }
    )")) << f.error();
    for (int i = 0; i < 400 && f.str("got") == "no"; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        f.wfc.update(f.vm);
    }
    EXPECT_EQ(f.str("got"), "true 40");
    ASSERT_TRUE(f.run(R"(
      local r
      for i = 1, 100000 do r = wfc.poll(polled) if r then break end end
      p = r and tostring(r.ok) or "still running"
    )")) << f.error();
    // poll may have caught it running; it finishes in milliseconds
    for (int i = 0; i < 400 && f.str("p") == "still running"; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
        ASSERT_TRUE(f.run("local r = wfc.poll(polled) if r then p = tostring(r.ok) end"));
    }
    EXPECT_EQ(f.str("p"), "true");
    EXPECT_EQ(f.wfc.running(), 0u);
}

TEST(ScriptWfc, MistakesSayWhatIsWrong) {
    Fixture f;
    EXPECT_FALSE(f.run("wfc.solve{ tiles = { {name = 'a'} }, size = {3, 3}, allow = { {'a', '+q', 'b'} } }"));
    EXPECT_NE(f.error().find("'+q' is not a direction"), std::string::npos) << f.error();
    EXPECT_FALSE(f.run("wfc.solve{ tiles = { {name = 'a'} }, size = {3, 3}, allow = { {'a', '+x', 'b'} } }"));
    EXPECT_NE(f.error().find("unknown tile ('b')"), std::string::npos) << f.error();
    EXPECT_FALSE(f.run("wfc.solve{ size = {3, 3} }"));
    EXPECT_NE(f.error().find("tiles = {...}"), std::string::npos) << f.error();
    ASSERT_TRUE(f.run("d = table.concat(wfc.dirs('hex'), ' ')"));
    EXPECT_EQ(f.str("d"), "+q -q +r -r +q-r -q+r");
}

TEST(ScriptWfc, UnloadingAScriptForgetsItsProblems) {
    Fixture f;
    ASSERT_TRUE(f.run(std::string(kKit) + "wfc.solve{ name = 'x', tiles = kit, size = {4, 4} }", "level"));
    EXPECT_EQ(f.wfc.recipes().size(), 1u);
    f.vm.unload("level");
    EXPECT_EQ(f.wfc.recipes().size(), 0u);
}

// The editor's Copy as Lua: the table it writes, solved again, gives the same grid.
TEST(ScriptWfc, CopyAsLuaGivesTheSameProblemBack) {
    Fixture f;
    ASSERT_TRUE(f.run(std::string(kKit) + R"(
      local r = wfc.solve{ name = "cellar", tiles = kit, size = {14, 10}, seed = 21, border = "rock",
        fixed = {{x = 3, y = 3, tile = "cross"}},
        path = { tiles = {"straight", "corner", "tee", "cross"}, ends = {{3, 3}, {12, 8}}, exits = exits },
        counts = {{tiles = {"tee"}, max = 3}} }
      first = table.concat(r.map, "/")
      ok = tostring(r.ok)
    )")) << f.error();
    ASSERT_EQ(f.str("ok"), "true");
    ASSERT_FALSE(f.wfc.recipes().empty());
    const std::string lua = kke::wfc::toLua(f.wfc.recipes().back().recipe);
    ASSERT_TRUE(f.run("local r = " + lua + "\nsecond = table.concat(r.map, '/')")) << f.error() << "\n" << lua;
    EXPECT_EQ(f.str("second"), f.str("first")) << lua;
}
