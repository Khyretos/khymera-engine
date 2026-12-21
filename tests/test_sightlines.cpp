// G597: Sightlines (khy/ai/Sightlines.h) and sight.* (khy/ScriptSight.h): foes the player's character can't see are
// faded out, within a ray budget (CB's los.lua G507 moved into the engine).
#include "khy/ScriptSight.h"
#include "khy/ScriptVM.h"
#include "khy/ai/Sightlines.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <cmath>
#include <limits>
#include <map>
#include <string>
#include <vector>

using khy::ai::Sightlines;

namespace {

// A wall across x = `x` (everywhere, every height); rays count themselves.
struct Wall {
    float x = 5.0f;
    bool up = true;
    int rays = 0;
    Sightlines::Ray ray() {
        return [this](const glm::vec3& from, const glm::vec3& dir, float length) {
            ++rays;
            if (!up || std::abs(dir.x) < 1e-6f) return length;
            const float t = (x - from.x) / dir.x;
            return t >= 0.0f && t <= length ? t : length;
        };
    }
};

Sightlines::Settings onSettings(float fade = 0.0f) {
    Sightlines::Settings s;
    s.on = true;
    s.fade = fade;
    return s;
}

// The viewer at the origin facing +x (the camera too).
Sightlines::Viewer facingX() {
    Sightlines::Viewer v;
    v.facing = glm::vec3(1, 0, 0);
    v.look = glm::vec3(1, 0, 0);
    return v;
}

} // namespace

TEST(Sightlines, AFoeBehindAWallIsHiddenAndOneInTheOpenIsShown) {
    Wall wall;
    Sightlines s;
    s.setSettings(onSettings());
    s.setViewer(facingX());
    s.watch("behind", glm::vec3(10, 0, 0), 7, 0.0);  // the wall at 5 m between
    s.watch("open", glm::vec3(4, 0, 1), 8, 0.0);     // before the wall
    s.update(0.1f, 0.0, wall.ray());
    EXPECT_TRUE(s.hidden("behind"));
    EXPECT_FALSE(s.hidden("open"));
    EXPECT_FLOAT_EQ(s.opacity("behind"), 0.0f) << "no fade: gone at once";
    EXPECT_FLOAT_EQ(s.opacity("open"), 1.0f);
    // its copy is in the changes (to draw), the shown one isn't (nothing changed)
    ASSERT_EQ(s.changes().size(), 1u);
    EXPECT_EQ(s.changes()[0].instance, 7u);
    EXPECT_FLOAT_EQ(s.changes()[0].opacity, 0.0f);
    EXPECT_EQ(wall.rays, 4) << "behind: head, chest and knees all stopped (3); open: the head reaches (1)";
    // the wall goes (blown up): seen at the next check
    s.clearChanges();
    wall.up = false;
    s.watch("behind", glm::vec3(10, 0, 0), 7, 0.2);
    s.watch("open", glm::vec3(4, 0, 1), 8, 0.2);
    s.update(0.1f, 0.2, wall.ray());
    EXPECT_FALSE(s.hidden("behind"));
    EXPECT_FLOAT_EQ(s.opacity("behind"), 1.0f);
}

TEST(Sightlines, OffOrWithoutAViewerEverythingIsShownAndNoRaysAreCast) {
    Wall wall;
    Sightlines s;
    s.setViewer(facingX());
    s.watch("behind", glm::vec3(10, 0, 0), 7, 0.0);
    s.update(0.1f, 0.0, wall.ray());
    EXPECT_FALSE(s.hidden("behind")) << "off by default: a game switches it on";
    EXPECT_EQ(wall.rays, 0);
    s.setSettings(onSettings());
    s.clearViewer();
    s.update(0.1f, 0.05, wall.ray());
    EXPECT_FALSE(s.hidden("behind")) << "nobody sees (split screen, a menu): nothing hidden";
    EXPECT_EQ(wall.rays, 0);
    // on with a viewer: hidden; the viewer goes: shown again
    s.setViewer(facingX());
    s.update(0.1f, 0.1, wall.ray());
    EXPECT_TRUE(s.hidden("behind"));
    s.clearViewer();
    s.update(0.1f, 0.15, wall.ray());
    EXPECT_FALSE(s.hidden("behind"));
    EXPECT_FLOAT_EQ(s.opacity("behind"), 1.0f);
}

TEST(Sightlines, OutsideBothConesIsHiddenWithoutRaysAndTheCameraConeCounts) {
    Wall wall;
    wall.up = false;
    Sightlines s;
    s.setSettings(onSettings());
    Sightlines::Viewer v = facingX();
    s.setViewer(v);
    s.watch("behind me", glm::vec3(-8, 0, 0), 1, 0.0); // 180 degrees off where it faces and looks
    s.update(0.1f, 0.0, wall.ray());
    EXPECT_TRUE(s.hidden("behind me"));
    EXPECT_EQ(wall.rays, 0) << "the cone decides: no rays";
    // the camera turned round (the body still faces +x): the camera's cone has it, the rays decide (nothing in the way)
    v.look = glm::vec3(-1, 0, 0);
    s.setViewer(v);
    s.update(0.2f, 0.2, wall.ray());
    EXPECT_FALSE(s.hidden("behind me"));
    EXPECT_EQ(wall.rays, 1);
    EXPECT_EQ(Sightlines::withoutRays(s.settings(), v, glm::vec3(-8, 0, 0)), -1);
    // no direction given at all: the rays alone decide
    EXPECT_EQ(Sightlines::withoutRays(s.settings(), Sightlines::Viewer{}, glm::vec3(-8, 0, 0)), -1);
}

TEST(Sightlines, NearAndFarAreShownWithoutRays) {
    Wall wall; // in the way of both
    wall.x = 1.0f;
    Sightlines s;
    s.setSettings(onSettings());
    s.setViewer(facingX());
    s.watch("near", glm::vec3(2, 0, 0), 1, 0.0);  // under near (2.5 m): heard and felt
    s.watch("far", glm::vec3(70, 0, 0), 2, 0.0);  // past range (60 m)
    s.watch("mid", glm::vec3(20, 0, 0), 3, 0.0);
    s.update(0.1f, 0.0, wall.ray());
    EXPECT_FALSE(s.hidden("near"));
    EXPECT_FALSE(s.hidden("far"));
    EXPECT_TRUE(s.hidden("mid"));
    EXPECT_EQ(wall.rays, 3) << "only the middle one costs rays";
}

TEST(Sightlines, ARayStoppedWithinTheMarginStillReachesIt) {
    // what stops the ray is the foe's own body or what it holds, just before its middle
    Sightlines::Settings st = onSettings();
    const Sightlines::Viewer v = facingX();
    const glm::vec3 foe(10, 0, 0);
    int used = 0;
    auto stopsShort = [](float by) {
        return [by](const glm::vec3&, const glm::vec3&, float length) { return length - by; };
    };
    EXPECT_TRUE(Sightlines::sees(st, v, foe, stopsShort(0.5f), used)) << "0.5 m short, margin 0.6";
    EXPECT_FALSE(Sightlines::sees(st, v, foe, stopsShort(0.7f), used)) << "0.7 m short: something else is in the way";
    st.margin = 1.0f;
    EXPECT_TRUE(Sightlines::sees(st, v, foe, stopsShort(0.7f), used));
    // no ray given: nothing is ever in the way
    EXPECT_TRUE(Sightlines::sees(st, v, foe, Sightlines::Ray{}, used));
}

TEST(Sightlines, TheRayBudgetHoldsForManyFoesAndEachIsStillChecked) {
    Wall wall;
    Sightlines s;
    Sightlines::Settings st = onSettings();
    st.raysPerSecond = 70.0f;
    s.setSettings(st);
    s.setViewer(facingX());
    const int foes = 20;
    std::map<std::string, bool> everHidden;
    double now = 0.0;
    const float dt = 1.0f / 60.0f;
    for (int frame = 0; frame < 600; ++frame, now += double(dt)) { // 10 s
        for (int i = 0; i < foes; ++i) s.watch("foe" + std::to_string(i), glm::vec3(10, 0, float(i) - 10.0f), uint32_t(i + 1), now);
        s.update(dt, now, wall.ray());
        s.clearChanges();
        for (int i = 0; i < foes; ++i)
            if (s.hidden("foe" + std::to_string(i))) everHidden["foe" + std::to_string(i)] = true;
    }
    // 70 a second for 10 s, plus what may be saved up at the start (a quarter second) and one check's overrun
    EXPECT_LE(wall.rays, 700 + 18 + 3);
    EXPECT_GE(wall.rays, 600) << "the budget is used, not wasted";
    EXPECT_EQ(int(everHidden.size()), foes) << "every foe gets its turn (oldest check first)";
    EXPECT_EQ(s.rays(), uint64_t(wall.rays));
    EXPECT_GT(s.checks(), uint64_t(foes));
}

TEST(Sightlines, FewFoesAreCheckedEveryFewTenthsNotEveryFrame) {
    Wall wall;
    Sightlines s;
    s.setSettings(onSettings());
    s.setViewer(facingX());
    double now = 0.0;
    const float dt = 1.0f / 60.0f;
    for (int frame = 0; frame < 60; ++frame, now += double(dt)) { // 1 s, one foe behind the wall
        s.watch("foe", glm::vec3(10, 0, 0), 1, now);
        s.update(dt, now, wall.ray());
    }
    // checked at most every 0.15 s: 7 checks of 3 rays in a second (the Lua version: about 20 a second a foe)
    EXPECT_LE(wall.rays, 7 * 3);
    EXPECT_GE(wall.rays, 6 * 3);
}

TEST(Sightlines, TheFadeEasesOutAndInOverItsTime) {
    Wall wall;
    Sightlines s;
    Sightlines::Settings st = onSettings(0.2f);
    st.hiddenOpacity = 0.25f; // a hint of it stays
    s.setSettings(st);
    s.setViewer(facingX());
    s.watch("foe", glm::vec3(10, 0, 0), 4, 0.0);
    s.update(0.1f, 0.0, wall.ray());
    EXPECT_NEAR(s.opacity("foe"), 0.5f, 1e-5f) << "half way after half the fade";
    s.update(0.1f, 0.1, wall.ray());
    EXPECT_NEAR(s.opacity("foe"), 0.25f, 1e-5f) << "down to what a hidden one keeps, not under";
    s.update(0.1f, 0.12, wall.ray());
    EXPECT_NEAR(s.opacity("foe"), 0.25f, 1e-5f);
    ASSERT_FALSE(s.changes().empty());
    EXPECT_EQ(s.changes().back().instance, 4u);
    s.clearChanges();
    wall.up = false;
    s.update(0.1f, 0.3, wall.ray());
    EXPECT_NEAR(s.opacity("foe"), 0.75f, 1e-5f) << "seen: fading back in";
}

TEST(Sightlines, ForgottenAndUnwatchedCopiesAreShownAgain) {
    Wall wall;
    Sightlines s;
    s.setSettings(onSettings());
    s.setViewer(facingX());
    s.watch("a\nfoe", glm::vec3(10, 0, 0), 1, 0.0);
    s.watch("a\nother", glm::vec3(10, 0, 2), 2, 0.0);
    s.watch("b\nfoe", glm::vec3(10, 0, -2), 3, 0.0);
    s.update(0.1f, 0.0, wall.ray());
    s.clearChanges();
    s.forget("a\nfoe");
    ASSERT_EQ(s.changes().size(), 1u);
    EXPECT_EQ(s.changes()[0].instance, 1u);
    EXPECT_FLOAT_EQ(s.changes()[0].opacity, 1.0f);
    EXPECT_FALSE(s.contains("a\nfoe"));
    s.forget("nobody"); // nothing happens
    s.clearChanges();
    s.forgetPrefix("a\n"); // script a stopped
    ASSERT_EQ(s.changes().size(), 1u);
    EXPECT_EQ(s.changes()[0].instance, 2u);
    EXPECT_EQ(s.watched(), 1u);
    s.clearChanges();
    // b's foe not watched again for over a second (it died): shown and dropped
    s.update(0.1f, 1.5, wall.ray());
    EXPECT_EQ(s.watched(), 0u);
    ASSERT_EQ(s.changes().size(), 1u);
    EXPECT_EQ(s.changes()[0].instance, 3u);
    EXPECT_FLOAT_EQ(s.changes()[0].opacity, 1.0f);
    EXPECT_FALSE(s.hidden("b\nfoe"));
    EXPECT_FLOAT_EQ(s.opacity("b\nfoe"), 1.0f);
}

TEST(Sightlines, ANewCopyForAKeyShowsTheOldOne) {
    Wall wall;
    Sightlines s;
    s.setSettings(onSettings());
    s.setViewer(facingX());
    s.watch("foe", glm::vec3(10, 0, 0), 1, 0.0);
    s.update(0.1f, 0.0, wall.ray());
    s.clearChanges();
    s.watch("foe", glm::vec3(10, 0, 0), 2, 0.05); // respawned as another copy
    ASSERT_EQ(s.changes().size(), 2u);
    EXPECT_EQ(s.changes()[0].instance, 1u);
    EXPECT_FLOAT_EQ(s.changes()[0].opacity, 1.0f) << "the old copy shown again";
    EXPECT_EQ(s.changes()[1].instance, 2u);
    EXPECT_FLOAT_EQ(s.changes()[1].opacity, 0.0f) << "the new one hidden at once: no flash";
    EXPECT_FLOAT_EQ(s.opacity("foe"), 0.0f) << "the key is still out of sight";
    s.clearChanges();
    s.update(0.1f, 0.06, wall.ray());
    EXPECT_TRUE(s.changes().empty()) << "no fade left to draw: the new copy was given the key's at once";
}

// G620: what a hidden foe carries goes with it; put down, it shows again; picked up, it hides at once.
TEST(Sightlines, WhatAHiddenFoeCarriesFadesWithIt) {
    Wall wall;
    Sightlines s;
    s.setSettings(onSettings(0.2f));
    s.setViewer(facingX());
    const uint32_t bodyAndCrate[] = { 1, 2 };
    s.watch("foe", glm::vec3(10, 0, 0), bodyAndCrate, 2, 0.0);
    s.update(0.1f, 0.0, wall.ray());
    std::map<uint32_t, float> drawn;
    for (const auto& c : s.changes()) drawn[c.instance] = c.opacity;
    EXPECT_NEAR(drawn[1], 0.5f, 1e-5f);
    EXPECT_NEAR(drawn[2], 0.5f, 1e-5f) << "the crate fades with the body";
    s.clearChanges();
    s.update(0.1f, 0.1, wall.ray());
    // it puts the crate down: the crate is drawn again, the body stays hidden
    s.watch("foe", glm::vec3(10, 0, 0), bodyAndCrate, 1, 0.15);
    drawn.clear();
    for (const auto& c : s.changes()) drawn[c.instance] = c.opacity;
    EXPECT_FLOAT_EQ(drawn[2], 1.0f);
    s.clearChanges();
    // it picks up another (copy 3): hidden at once, no flash
    const uint32_t bodyAndOther[] = { 1, 3, 0, 3 }; // (0 and a copy twice are left out)
    s.watch("foe", glm::vec3(10, 0, 0), bodyAndOther, 4, 0.2);
    ASSERT_EQ(s.changes().size(), 1u);
    EXPECT_EQ(s.changes()[0].instance, 3u);
    EXPECT_FLOAT_EQ(s.changes()[0].opacity, 0.0f);
    s.clearChanges();
    // forgotten: both shown
    s.forget("foe");
    drawn.clear();
    for (const auto& c : s.changes()) drawn[c.instance] = c.opacity;
    EXPECT_EQ(drawn.size(), 2u);
    EXPECT_FLOAT_EQ(drawn[1], 1.0f);
    EXPECT_FLOAT_EQ(drawn[3], 1.0f);
}

TEST(Sightlines, BadSettingsAreKeptSane) {
    Sightlines s;
    Sightlines::Settings st;
    st.raysPerSecond = -5.0f;
    st.coneDegrees = 400.0f;
    st.fade = std::numeric_limits<float>::quiet_NaN();
    st.hiddenOpacity = 3.0f;
    st.heights[1] = std::numeric_limits<float>::infinity();
    s.setSettings(st);
    EXPECT_EQ(s.settings().raysPerSecond, 0.0f);
    EXPECT_EQ(s.settings().coneDegrees, 180.0f);
    EXPECT_EQ(s.settings().fade, Sightlines::Settings{}.fade);
    EXPECT_EQ(s.settings().hiddenOpacity, 1.0f);
    EXPECT_EQ(s.settings().heights[1], Sightlines::Settings{}.heights[1]);
    // no rays a second: what needs rays waits; what the cone decides still goes
    Wall wall;
    st = onSettings();
    st.raysPerSecond = 0.0f;
    s.setSettings(st);
    s.setViewer(facingX());
    s.watch("ahead", glm::vec3(10, 0, 0), 1, 0.0);
    s.watch("behind", glm::vec3(-10, 0, 0), 2, 0.0);
    for (int i = 0; i < 10; ++i) s.update(0.1f, 0.1 * i, wall.ray());
    EXPECT_EQ(wall.rays, 0) << "nothing saved up, nothing spent";
    EXPECT_FALSE(s.hidden("ahead")) << "never checked: shown";
    EXPECT_TRUE(s.hidden("behind"));
}

// ---- sight.* in Lua ----------------------------------------------------------------------------------------------

namespace {

double globalNumber(khy::ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    const double v = lua_tonumber(vm.state(), -1);
    lua_pop(vm.state(), 2);
    return v;
}
bool globalBool(khy::ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    const bool v = lua_toboolean(vm.state(), -1) != 0;
    lua_pop(vm.state(), 2);
    return v;
}

struct LuaFixture {
    khy::ScriptVM vm;
    khy::ScriptSight sight;
    Wall wall;
    std::map<uint32_t, float> drawn; // instance -> opacity the engine drew it at
    LuaFixture() {
        sight.setRay(wall.ray());
        sight.setOpacity([this](uint32_t inst, float a) { drawn[inst] = a; });
        sight.bind(vm);
    }
    bool run(const std::string& code, const std::string& source = "console") { return vm.runString(code, source); }
    void step(double now, float dt = 0.1f) {
        vm.updateTimers(now);
        sight.update(dt);
    }
};

} // namespace

TEST(ScriptSight, AGameSwitchesItOnWatchesAFoeAndTheEngineFadesItsCopy) {
    LuaFixture f;
    ASSERT_TRUE(f.run("sight.setup{on = true, fade = 0, raysPerSecond = 70, cone = 100, heights = {1.6, 1.0, 0.4}}\n"
                      "sight.viewer(Vec(0, 0, 0), Vec(1, 0, 0), Vec(1, 0, 0))\n"
                      "h0, o0 = sight.watch('rival', Vec(10, 0, 0), 42)"));
    EXPECT_FALSE(globalBool(f.vm, "h0")) << "not checked yet";
    EXPECT_EQ(globalNumber(f.vm, "o0"), 1.0);
    f.step(0.0);
    EXPECT_FLOAT_EQ(f.drawn[42], 0.0f) << "behind the wall: faded out";
    ASSERT_TRUE(f.run("h1, o1 = sight.hidden('rival')"));
    EXPECT_TRUE(globalBool(f.vm, "h1"));
    EXPECT_EQ(globalNumber(f.vm, "o1"), 0.0);
    // the viewer turns to a place without the wall in the way: the rays reach it
    f.wall.up = false;
    ASSERT_TRUE(f.run("sight.watch('rival', Vec(10, 0, 0), 42)"));
    f.step(0.2);
    EXPECT_FLOAT_EQ(f.drawn[42], 1.0f);
    ASSERT_TRUE(f.run("s = sight.stats(); w, on, rays = s.watched, s.on, s.rays"));
    EXPECT_EQ(globalNumber(f.vm, "w"), 1.0);
    EXPECT_TRUE(globalBool(f.vm, "on"));
    EXPECT_EQ(globalNumber(f.vm, "rays"), 4.0);
    // forgotten: drawn again (it already is), no longer watched
    ASSERT_TRUE(f.run("sight.forget('rival'); n = sight.stats().watched"));
    EXPECT_EQ(globalNumber(f.vm, "n"), 0.0);
}

TEST(ScriptSight, ABodyAndWhatItCarriesAreWatchedAsOne) {
    LuaFixture f;
    ASSERT_TRUE(f.run("sight.setup{on = true, fade = 0}\nsight.viewer(Vec(0, 0, 0), Vec(1, 0, 0))\n"
                      "sight.watch('rival', Vec(10, 0, 0), {11, 12})"));
    f.step(0.0);
    EXPECT_FLOAT_EQ(f.drawn[11], 0.0f);
    EXPECT_FLOAT_EQ(f.drawn[12], 0.0f) << "the crate it carries goes too";
    ASSERT_TRUE(f.run("sight.watch('rival', Vec(10, 0, 0), {11})")); // put down
    EXPECT_FLOAT_EQ(f.drawn[12], 0.0f) << "drawn at the next update";
    f.step(0.05);
    EXPECT_FLOAT_EQ(f.drawn[12], 1.0f);
}

TEST(ScriptSight, KeysBelongToTheirScriptAndAStoppedScriptShowsWhatItHid) {
    LuaFixture f;
    ASSERT_TRUE(f.run("sight.setup{on = true, fade = 0}\nsight.viewer(Vec(0, 0, 0), Vec(1, 0, 0))", "game/los.lua"));
    ASSERT_TRUE(f.run("sight.watch(1, Vec(10, 0, 0), 5)", "game/ally.lua"));
    ASSERT_TRUE(f.run("sight.watch(1, Vec(10, 0, 3), 6)", "game/rival.lua"));
    f.step(0.0);
    EXPECT_FLOAT_EQ(f.drawn[5], 0.0f);
    EXPECT_FLOAT_EQ(f.drawn[6], 0.0f);
    ASSERT_TRUE(f.run("h = sight.hidden(1)", "game/ally.lua"));
    EXPECT_TRUE(globalBool(f.vm, "h", "game/ally.lua"));
    ASSERT_TRUE(f.run("h = sight.hidden(1)", "console"));
    EXPECT_FALSE(globalBool(f.vm, "h")) << "another script's key 1 is another key";
    f.sight.release("game/ally.lua");
    EXPECT_FLOAT_EQ(f.drawn[5], 1.0f) << "its script stopped: shown";
    EXPECT_FLOAT_EQ(f.drawn[6], 0.0f);
    // the script that set sight up stops: sight goes off, the rest fade back in
    f.sight.release("game/los.lua");
    EXPECT_FALSE(f.sight.lines().settings().on);
    ASSERT_TRUE(f.run("sight.watch(1, Vec(10, 0, 3), 6)", "game/rival.lua"));
    f.step(0.1);
    EXPECT_FLOAT_EQ(f.drawn[6], 1.0f);
}

TEST(ScriptSight, ViewerFalseShowsEverythingAndBadArgumentsAreErrors) {
    LuaFixture f;
    ASSERT_TRUE(f.run("sight.setup{on = true, fade = 0}\nsight.viewer(Vec(0, 0, 0), Vec(1, 0, 0))\nsight.watch('a', Vec(10, 0, 0), 9)"));
    f.step(0.0);
    EXPECT_FLOAT_EQ(f.drawn[9], 0.0f);
    ASSERT_TRUE(f.run("sight.viewer(false)\nsight.watch('a', Vec(10, 0, 0), 9)"));
    f.step(0.1);
    EXPECT_FLOAT_EQ(f.drawn[9], 1.0f) << "split screen: one picture for two, nothing hidden";
    EXPECT_FALSE(f.run("sight.setup(5)"));
    EXPECT_FALSE(f.run("sight.watch()"));
    EXPECT_FALSE(f.run("sight.viewer(Vec(0/0, 0, 0))"));
    EXPECT_FALSE(f.run("sight.watch('a', Vec(10, 0, 0), 'body')"));
    EXPECT_FALSE(f.run("sight.watch('a', Vec(10, 0, 0), {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17})"));
    // the cost over a whole second is kept for the HUD / proof logs
    for (int i = 0; i < 12; ++i) {
        ASSERT_TRUE(f.run("sight.viewer(Vec(0, 0, 0), Vec(1, 0, 0))\nsight.watch('a', Vec(10, 0, 0), 9)"));
        f.step(0.2 + 0.1 * i);
    }
    EXPECT_GT(f.sight.raysLastSecond(), 0u);
    EXPECT_GE(f.sight.msLastSecond(), 0.0);
    ASSERT_TRUE(f.run("r = sight.stats().raysPerSecond"));
    EXPECT_EQ(globalNumber(f.vm, "r"), double(f.sight.raysLastSecond()));
}
