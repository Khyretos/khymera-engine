// water.* in Lua (khy/ScriptWater.h, ENG-F30).
#include "khy/ScriptVM.h"
#include "khy/Steps.h"
#include "khy/ScriptWater.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

using namespace khy;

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

// G945 (KD's lake on the phone, biomes' G477): in a light wind a lake kept only one wave its grid could draw, even
// parallel crests that read as light and dark bands. Now every wave is long enough to draw and they cross.
TEST(ScriptWater, ALightWindLakeHasCrossingWavesItsGridCanDraw) {
    Fixture f;
    ASSERT_TRUE(f.run("id = water.lake{size = 60, level = 0, wind = 1}"));
    const ScriptWater::Lake& lake = *f.water.lakes().back();
    const float cell = 60.0f / 120.0f; // the lake's mesh: half a metre a cell here
    const auto& waves = lake.waves.waves();
    ASSERT_GE(waves.size(), 3u);
    float widest = 0.0f;
    for (size_t i = 0; i < waves.size(); ++i) {
        EXPECT_GE(waves[i].wavelength, 4.5f * cell - 1e-4f) << "wave " << i << " would be faded out by ocean.vert";
        EXPECT_LT(waves[i].amplitude, 0.05f) << "still a light wind's ripple";
        for (size_t j = 0; j < i; ++j) widest = std::max(widest, std::acos(std::clamp(glm::dot(waves[i].direction, waves[j].direction), -1.0f, 1.0f)));
    }
    EXPECT_GT(widest, 1.5f) << "the waves cross instead of all running one way";
    // Fix 1 (phone 521b9f99a): no higher than the grid drew before. Wind 1 is a quarter of OceanWaves' heights: the 2 m
    // wave whole (2/30 m) and a fifth of the 1.22 m one (2.44 cells: 1.22/30 x 0.8 x 0.22), about 1.85 cm in all,
    // under the 3 cm KD's lake stands over its grass. All four drawn at full height were 3.2 cm.
    float sum = 0.0f;
    for (const auto& w : waves) sum += w.amplitude;
    EXPECT_LE(sum, 0.25f * (2.0f / 30.0f + 1.22f / 30.0f * 0.8f * 0.22f) + 1e-4f) << "a lake 3 cm over the grass must not show its bed or spill";
    EXPECT_GT(sum, 0.015f) << "still moves";
    EXPECT_NEAR(lake.ripples, 0.6f, 1e-6f);
    // Fix 2 (phone dbd4c24c8): four waves of one length and one height crossed into an even grid of round bumps. Now
    // the heights fall wave by wave and no two lengths are near a whole ratio (they never fall back in step).
    // Fix 5 (phone c4c650beb, dots 5 m apart): no two lengths within 30% of each other, each wave as steep as the next.
    for (size_t i = 1; i < waves.size() && i < 4; ++i) {
        EXPECT_GT(waves[i - 1].wavelength, waves[i].wavelength * 1.3f) << "waves " << i - 1 << " and " << i << " too near in length";
        EXPECT_NEAR(waves[i].amplitude / waves[i].wavelength, waves[0].amplitude / waves[0].wavelength, 1e-4f) << "wave " << i << "'s steepness";
    }
    // Fix 6 (phone cbeb2c006, long bands): no two crest lines near parallel (two such trains beat into bands).
    for (size_t i = 1; i < waves.size() && i < 4; ++i)
        for (size_t j = 0; j < i; ++j) {
            const float cosLine = std::fabs(glm::dot(glm::normalize(waves[i].direction), glm::normalize(waves[j].direction)));
            EXPECT_LT(cosLine, std::cos(0.6f)) << "waves " << j << " and " << i << ": crest lines under 35 degrees apart";
        }
    for (size_t i = 1; i < waves.size() && i < 4; ++i) {
        EXPECT_LT(waves[i].amplitude, waves[i - 1].amplitude * 0.95f) << "wave " << i << ": one wave leads, the rest break it up";
        for (size_t j = 0; j < i; ++j) {
            const float ratio = std::max(waves[i].wavelength, waves[j].wavelength) / std::min(waves[i].wavelength, waves[j].wavelength);
            EXPECT_GT(std::fabs(ratio - std::round(ratio)), 0.08f) << "waves " << j << " and " << i << " in step";
        }
    }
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

// The open sea (water.sea): everywhere at its level where no lake is, one at a time.
TEST(ScriptWater, TheSeaIsEverywhereALakeIsNot) {
    Fixture f;
    ASSERT_TRUE(f.run("sea = water.sea{level = -1.5, wind = 0}\n"
                      "lake = water.lake{x = 0, z = 0, size = 20, level = 4, wind = 0}\n"
                      "far = water.height(3000, -2500)\n"
                      "here = water.height(2, 2)\n"
                      "d = water.depth(500, -11.5, 0)"));
    EXPECT_NEAR(globalNumber(f.vm, "far"), -1.5, 1e-5);
    EXPECT_NEAR(globalNumber(f.vm, "here"), 4.0, 1e-5);
    EXPECT_NEAR(globalNumber(f.vm, "d"), 10.0, 1e-5);
    ASSERT_TRUE(f.run("again = water.sea{level = 2, wind = 0}\nfar = water.height(-900, 40)"));
    EXPECT_EQ(f.water.lakes().size(), 2u); // the lake and one sea
    EXPECT_NEAR(globalNumber(f.vm, "far"), 2.0, 1e-5);
    ASSERT_TRUE(f.run("water.remove(again)\ngone = water.height(-900, 40)"));
    EXPECT_TRUE(globalIsNil(f.vm, "gone"));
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

    for (const float t : khy::stepsBelow<float>(0.0f, 6.0f, 0.05f)) {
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

// The water's edge (ENG-F87): a river and a lake tell who listens (ScriptModule: the
// terrain) where they are, how high the bank gets wet and their level there; with
// the ground known each point of the drawn surface knows how deep it is.
TEST(ScriptWater, NewWaterTellsTheLandWhereItIs) {
    Fixture f;
    int told = 0;
    float bankSeen = 0.0f, levelSeen = -1.0f;
    bool farSeen = true;
    f.water.setGround([](const glm::vec2&, float& out) {
        out = 0.0f;
        return true;
    });
    f.water.setOnWater([&](const glm::vec2& lo, const glm::vec2& hi, float bank, const ScriptWater::Level& level) {
        ++told;
        bankSeen = bank;
        EXPECT_LT(lo.x, hi.x);
        float l = 0.0f;
        if (level(glm::vec2((lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f), l)) levelSeen = l;
        farSeen = level(glm::vec2(1000.0f, 1000.0f), l);
    });
    ASSERT_TRUE(f.run("water.river{path = {Vec(0, 5, 0), Vec(20, 5, 0), Vec(40, 5, 0)}, width = 6, bank = 1.5}"));
    EXPECT_EQ(told, 1);
    EXPECT_FLOAT_EQ(bankSeen, 1.5f);
    EXPECT_NEAR(levelSeen, 5.0f, 1e-4f);
    EXPECT_FALSE(farSeen); // a river's level is only near it
    ASSERT_TRUE(f.run("water.lake{x = 0, z = 0, size = 20, level = 2, foam = 0, shallows = 2}"));
    EXPECT_EQ(told, 2);
    EXPECT_FLOAT_EQ(bankSeen, 1.0f); // the default
    EXPECT_NEAR(levelSeen, 2.0f, 1e-4f);
    const ScriptWater::Lake& lake = *f.water.lakes().back();
    EXPECT_EQ(lake.foam, 0.0f);
    EXPECT_EQ(lake.shallows, 2.0f);
}

// Extra foam: on the outside of a bend (more the sharper it turns), none on the
// inside or on a straight, and where the water runs fast down a steep stretch.
TEST(ScriptWater, FoamGathersOnTheOutsideOfBendsAndInRapids) {
    const glm::vec3 a(0, 5, 0), b(10, 5, 0), straight(20, 5, 0), left(17, 5, 7), sharp(10, 5, 10);
    EXPECT_EQ(ScriptWater::riverFoam(a, b, straight, -1.0f, 0.8f), 0.0f);
    // Turning toward +z (riverSurface's +side): the outer bank is across < 0.
    const float outer = ScriptWater::riverFoam(a, b, left, -1.0f, 0.8f), inner = ScriptWater::riverFoam(a, b, left, 1.0f, 0.8f);
    EXPECT_GT(outer, 0.2f);
    EXPECT_EQ(inner, 0.0f);
    EXPECT_GE(ScriptWater::riverFoam(a, b, sharp, -1.0f, 0.8f), outer);
    EXPECT_GT(ScriptWater::riverFoam(a, glm::vec3(10, 3, 0), glm::vec3(20, 1, 0), 0.0f, 0.8f), 0.4f); // rapids
    EXPECT_EQ(ScriptWater::riverFoam(a, b, straight, 0.0f, 0.0f), 0.0f);
    // The drawn ribbon can be finer across than the five the tests above use.
    std::vector<glm::vec3> positions;
    std::vector<uint32_t> indices;
    ScriptWater::riverSurface({ a, b, straight }, 2.0f, positions, indices, nullptr, 0.0f, ScriptWater::kRiverAcross);
    EXPECT_EQ(positions.size(), size_t(3 * ScriptWater::kRiverAcross));
}

// Kees, 2026-11-07: the river ran about twice too fast. Its waves travelled at the
// open sea's speed (about 2 m/s for the 2 m waves a river's mesh draws, across the
// current); now 0.3 of it, and the current on flat ground is 0.6 m/s.
TEST(ScriptWater, ARiversWavesTravelSlowerThanTheSeas) {
    OceanWaves sea;
    sea.setWind(2.0f, 0.5f, 0.3f);
    std::vector<glm::vec4> full, slow;
    sea.toGpu(full);
    sea.speed = 0.5f;
    sea.toGpu(slow);
    for (int i = 0; i < OceanWaves::kMaxWaves; ++i) EXPECT_NEAR(slow[5][i], full[5][i] * 0.5f, 1e-5f);
    sea.speed = 0.0f; // a pattern that stands still
    const glm::vec3 a = sea.displacement({ 3.0f, 4.0f }, 0.0f), b = sea.displacement({ 3.0f, 4.0f }, 5.0f);
    EXPECT_NEAR(glm::length(a - b), 0.0f, 1e-5f);

    Fixture f;
    ASSERT_TRUE(f.run("water.river{path = {Vec(0, 5, 0), Vec(20, 5, 0), Vec(40, 5, 0)}, width = 7, wind = 1.5, direction = 30}"));
    ASSERT_EQ(f.water.lakes().size(), size_t(1));
    const ScriptWater::Lake& river = *f.water.lakes()[0];
    EXPECT_FLOAT_EQ(river.flow, ScriptWater::kRiverFlow);
    EXPECT_FLOAT_EQ(river.waveSpeed, ScriptWater::kRiverWaveSpeed);
    f.water.update(0.0f);
    std::vector<glm::vec4> gpu;
    river.waves.toGpu(gpu);
    for (int i = 0; i < int(river.waves.waves().size()); ++i) {
        const float c = gpu[5][i] / gpu[size_t(i)].z; // phase speed omega / k
        EXPECT_LT(c, 0.8f) << "wave " << i;
    }
}

// How fast a river runs is the game's (water.river / water.set flow, waveSpeed) times
// the player's "River flow speed" (graphics.waterFlow): 0 holds it still.
TEST(ScriptWater, ARiversFlowIsTheGamesTimesThePlayers) {
    Fixture f;
    ASSERT_TRUE(f.run("id = water.river{path = {Vec(0, 5, 0), Vec(20, 5, 0), Vec(40, 5, 0)}, width = 6, wind = 3, flow = 1, waveSpeed = 0.5}"));
    const ScriptWater::Lake& river = *f.water.lakes()[0];
    EXPECT_FLOAT_EQ(river.flow, 1.0f);
    EXPECT_FLOAT_EQ(river.waveSpeed, 0.5f);
    f.water.setFlowSetting(2.0f);
    f.water.update(0.0f);
    EXPECT_FLOAT_EQ(river.waves.speed, 1.0f);
    f.water.setFlowSetting(5.0f); // out of range: twice at most
    EXPECT_FLOAT_EQ(f.water.flowSetting(), 2.0f);

    f.water.setFlowSetting(0.0f);
    f.water.update(0.3f);
    float h0 = 0, h1 = 0;
    ASSERT_TRUE(f.water.height({ 20.0f, 0.5f }, h0));
    f.water.update(0.7f);
    ASSERT_TRUE(f.water.height({ 20.0f, 0.5f }, h1));
    EXPECT_NEAR(h0, h1, 1e-5f); // still water: neither the waves nor the drift move

    ASSERT_TRUE(f.run("water.set(id, {flow = 0.3, waveSpeed = 0.1})"));
    EXPECT_FLOAT_EQ(river.flow, 0.3f);
    EXPECT_FLOAT_EQ(river.waveSpeed, 0.1f);
    ASSERT_TRUE(f.run("water.set(id, {flow = 50, waveSpeed = -1})"));
    EXPECT_FLOAT_EQ(river.flow, 10.0f);
    EXPECT_FLOAT_EQ(river.waveSpeed, 0.0f);
}
