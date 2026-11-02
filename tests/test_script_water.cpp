// water.* in Lua (kke/ScriptWater.h, ENG-F30).
#include "kke/ScriptVM.h"
#include "kke/ScriptWater.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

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

// A river (ENG-F87): its surface follows the path's heights downhill,
// across its width and not beyond, and never climbs.
TEST(ScriptWater, ARiverFollowsItsPathDownhillAndNotBeyondItsBanks) {
    Fixture f;
    // Down a slope along x, with a bump that the water must not climb.
    ASSERT_TRUE(f.run("id = water.river{path = {Vec(0, 10, 0), Vec(10, 8, 0), Vec(20, 8.5, 0), Vec(30, 6, 0), Vec(40, 4, 0)},"
                      " width = 4, wind = 0}\n"
                      "top = water.height(0, 0)\n"
                      "mid = water.height(30, 1)\n"
                      "bump = water.height(20, 0)\n"
                      "far = water.height(30, 6)\n"
                      "n = water.lakes()"));
    EXPECT_EQ(globalNumber(f.vm, "n"), 1.0);
    EXPECT_NEAR(globalNumber(f.vm, "top"), 10.0, 1e-4);
    EXPECT_LE(globalNumber(f.vm, "bump"), 8.0 + 1e-4); // held at the level before it
    EXPECT_NEAR(globalNumber(f.vm, "mid"), 6.0, 0.6);   // the corners are rounded, the heights not raised
    EXPECT_TRUE(globalIsNil(f.vm, "far"));               // 6 m off a 4 m river (2.8 m to its ribbon's edge)
    EXPECT_FALSE(f.run("water.river{path = {Vec(0, 0, 0)}}")); // one point is no river
}

// The drawn surface: five vertices across each point, at the path's height,
// two triangles per quad.
TEST(ScriptWater, ARiversSurfaceIsARibbonAlongThePath) {
    std::vector<glm::vec3> path{ { 0, 5, 0 }, { 10, 4, 0 }, { 20, 3, 5 } };
    std::vector<glm::vec3> positions;
    std::vector<uint32_t> indices;
    ScriptWater::riverSurface(path, 2.0f, positions, indices);
    ASSERT_EQ(positions.size(), path.size() * 5);
    EXPECT_EQ(indices.size(), (path.size() - 1) * 4 * 6);
    for (size_t i = 0; i < path.size(); ++i)
        for (size_t k = 0; k < 5; ++k) {
            const glm::vec3& p = positions[i * 5 + k];
            EXPECT_FLOAT_EQ(p.y, path[i].y);
            EXPECT_NEAR(glm::length(glm::vec2(p.x - path[i].x, p.z - path[i].z)), std::abs(float(k) * 0.5f - 1.0f) * 2.0f, 1e-4f);
        }
    for (uint32_t i : indices) EXPECT_LT(i, positions.size());
    // The ends of a smoothed path stay where they were, the heights never climb.
    const std::vector<glm::vec3> s = ScriptWater::smoothRiver({ { 0, 3, 0 }, { 1, 3, 1 }, { 2, 4, 1 }, { 3, 2, 2 } });
    EXPECT_EQ(s.front(), glm::vec3(0, 3, 0));
    EXPECT_EQ(s.back().x, 3.0f);
    for (size_t i = 1; i < s.size(); ++i) EXPECT_LE(s[i].y, s[i - 1].y);
}

// The water flows downstream: along the path, faster down a steep stretch,
// slower at the banks, still with flow = 0. The two drift cycles always add
// up to one and each restarts only when its weight is nothing.
TEST(ScriptWater, ARiverFlowsDownstreamFasterDownSlopes) {
    const glm::vec3 a(0, 5, 0), b(10, 5, 0), steep(10, 3, 0);
    const glm::vec2 flat = ScriptWater::riverFlow(a, b, 0.0f, 1.0f);
    EXPECT_NEAR(flat.x, 1.0f, 1e-5f);
    EXPECT_NEAR(flat.y, 0.0f, 1e-5f);
    EXPECT_GT(ScriptWater::riverFlow(a, steep, 0.0f, 1.0f).x, 2.0f);
    EXPECT_LE(ScriptWater::riverFlow(a, steep, 0.0f, 1.0f).x, 2.5f + 1e-5f);
    EXPECT_NEAR(ScriptWater::riverFlow(a, b, 1.0f, 1.0f).x, 0.6f, 1e-5f);
    EXPECT_EQ(ScriptWater::riverFlow(a, b, 0.0f, 0.0f), glm::vec2(0.0f));
    EXPECT_LT(ScriptWater::riverFlow(b, a, 0.0f, 1.0f).x, 0.0f); // the other way down the path

    std::vector<glm::vec3> positions;
    std::vector<uint32_t> indices;
    std::vector<glm::vec2> velocity;
    ScriptWater::riverSurface({ a, b, { 20, 4, 0 } }, 2.0f, positions, indices, &velocity, 0.8f);
    ASSERT_EQ(velocity.size(), positions.size());
    for (size_t i = 0; i < velocity.size(); ++i) EXPECT_GT(velocity[i].x, 0.0f);
    EXPECT_GT(velocity[2].x, velocity[0].x); // the middle outruns the bank

    for (float t = 0.0f; t < 6.0f; t += 0.05f) {
        const ScriptWater::FlowBlend f = ScriptWater::flowBlend(t);
        EXPECT_GE(f.weightA, 0.0f);
        EXPECT_LE(f.weightA, 1.0f);
        EXPECT_GE(f.a, 0.0f);
        EXPECT_LT(f.a, ScriptWater::kFlowPeriod + 1e-4f);
        if (f.a < 0.06f) {
            EXPECT_LT(f.weightA, 0.07f); // cycle A restarts unseen
        }
        if (f.b < 0.06f) {
            EXPECT_GT(f.weightA, 1.0f - 0.07f); // and B
        }
    }
}

// With waves and flow, the height floats ride is the drawn one: it moves on
// with time and stays near the level.
TEST(ScriptWater, AFlowingRiversRipplesMoveAndStayNearItsLevel) {
    Fixture f;
    ASSERT_TRUE(f.run("water.river{path = {Vec(0, 5, 0), Vec(20, 5, 0), Vec(40, 5, 0)}, width = 6, wind = 3, flow = 1}"));
    float h0 = 0, h1 = 0;
    ASSERT_TRUE(f.water.height({ 20.0f, 0.5f }, h0));
    f.water.update(0.7f);
    ASSERT_TRUE(f.water.height({ 20.0f, 0.5f }, h1));
    EXPECT_NEAR(h0, 5.0f, 0.5f);
    EXPECT_NEAR(h1, 5.0f, 0.5f);
    EXPECT_NE(h0, h1);
}
