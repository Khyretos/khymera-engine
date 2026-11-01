// water.* in Lua (kke/ScriptWater.h, ENG-F30).
#include "kke/ScriptVM.h"
#include "kke/ScriptWater.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <algorithm>
#include <cmath>
#include <string>

using namespace kke;

namespace {

double globalNumber(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    const double v = lua_tonumber(vm.state(), -1);
    lua_pop(vm.state(), 2);
    return v;
}
bool globalIsNil(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    const bool v = lua_isnil(vm.state(), -1);
    lua_pop(vm.state(), 2);
    return v;
}

struct Fixture {
    ScriptVM vm;
    ScriptWater water{ nullptr };
    Fixture() { water.bind(vm); }
    bool run(const std::string& code, const std::string& source = "console") { return vm.runString(code, source); }
};

} // namespace

// A calm lake: its height is its level inside it, and nothing outside.
TEST(ScriptWater, AStillLakeHasItsLevelInsideAndNothingOutside) {
    Fixture f;
    ASSERT_TRUE(f.run("id = water.lake{x = 10, z = -5, size = 40, level = 3, wind = 0}\n"
                      "h = water.height(12, -8)\n"
                      "out = water.height(50, -5)\n"
                      "d = water.depth(12, 1, -8)\n"
                      "n = water.lakes()"));
    EXPECT_EQ(globalNumber(f.vm, "n"), 1.0);
    EXPECT_NEAR(globalNumber(f.vm, "h"), 3.0, 1e-5);
    EXPECT_TRUE(globalIsNil(f.vm, "out"));
    EXPECT_NEAR(globalNumber(f.vm, "d"), 2.0, 1e-5);
}

// Wind makes waves (the height moves with time), kept small on a lake.
TEST(ScriptWater, WindMakesSmallWaves) {
    Fixture f;
    ASSERT_TRUE(f.run("id = water.lake{size = 30, level = 1, wind = 6, direction = 45}"));
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < 120; ++i) {
        f.water.update(1.0f / 30.0f);
        float h = 0.0f;
        ASSERT_TRUE(f.water.height(glm::vec2(2.0f, 3.0f), h));
        lo = std::min(lo, h);
        hi = std::max(hi, h);
    }
    EXPECT_GT(hi - lo, 0.02f);
    EXPECT_LT(hi - lo, 1.5f);
    EXPECT_NEAR(0.5f * (hi + lo), 1.0f, 0.4f);
    ASSERT_TRUE(f.run("water.set(id, {wind = 0, level = 2})\nh = water.height(2, 3)"));
    EXPECT_NEAR(globalNumber(f.vm, "h"), 2.0, 1e-5);
}

// A script's lakes go with it; water.remove takes one away.
TEST(ScriptWater, LakesGoWithTheirScript) {
    Fixture f;
    ASSERT_TRUE(f.run("a = water.lake{x = 0, size = 10}", "pond.lua"));
    ASSERT_TRUE(f.run("b = water.lake{x = 100, size = 10}", "other.lua"));
    EXPECT_EQ(f.water.lakes().size(), 2u);
    f.water.release("pond.lua");
    EXPECT_EQ(f.water.lakes().size(), 1u);
    ASSERT_TRUE(f.run("water.remove(b)", "other.lua"));
    EXPECT_EQ(f.water.lakes().size(), 0u);
    EXPECT_FALSE(f.run("water.set(99, {level = 1})"));
}
