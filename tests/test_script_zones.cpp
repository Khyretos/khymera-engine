// zone.* in Lua (kke/ScriptZones.h, docs/ZONES.md).
#include "kke/ScriptVM.h"
#include "kke/ScriptZones.h"

#include <gtest/gtest.h>
#include <lua.h>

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
std::string globalString(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
    lua_pop(vm.state(), 2);
    return v;
}
std::string lastError(const ScriptVM& vm) { return vm.errors().empty() ? std::string() : vm.errors().back().message; }

struct Fixture {
    ScriptVM vm;
    ScriptZones zones;
    std::vector<ZoneSubject> subjects;
    Fixture() {
        zones.bind(vm);
        vm.onUnload = [this](const std::string& source) { zones.release(source); };
    }
    bool run(const std::string& code, const std::string& source = "console") { return vm.runString(code, source); }
    void frame(glm::vec3 playerAt) {
        subjects.clear();
        subjects.push_back({ "player", 1, playerAt });
        zones.tracked(vm, subjects);
        zones.update(1.0f / 60.0f, vm, subjects);
    }
};

const char* kDoor = R"(
  entered, left, stayed, hookEnter, hookLeave = 0, 0, 0, 0, 0
  who = ""
  id = zone.add{ name = "door", pos = Vec(0, 1, 0), size = Vec(2, 2, 2),
    onEnter = function(e) entered = entered + 1; who = e.kind .. e.id end,
    onLeave = function(e) left = left + 1 end,
    inside = function(e, dt) stayed = stayed + 1 end }
  hook.Add("ZoneEnter", "t", function(e) hookEnter = hookEnter + 1 end)
  hook.Add("ZoneLeave", "t", function(e) hookLeave = hookLeave + 1 end)
)";

} // namespace

TEST(ScriptZones, CallsBackWhenSomethingEntersStaysAndLeaves) {
    Fixture f;
    ASSERT_TRUE(f.run(kDoor)) << lastError(f.vm);
    f.frame({ 10, 0, 0 });
    EXPECT_EQ(globalNumber(f.vm, "entered"), 0);
    f.frame({ 0, 1, 0 });
    EXPECT_EQ(globalNumber(f.vm, "entered"), 1);
    EXPECT_EQ(globalString(f.vm, "who"), "player1");
    EXPECT_EQ(globalNumber(f.vm, "hookEnter"), 1);
    f.frame({ 0.2f, 1, 0 });
    f.frame({ 0.3f, 1, 0 });
    EXPECT_EQ(globalNumber(f.vm, "stayed"), 2);
    f.frame({ 10, 0, 0 });
    EXPECT_EQ(globalNumber(f.vm, "left"), 1);
    EXPECT_EQ(globalNumber(f.vm, "hookLeave"), 1);
}

TEST(ScriptZones, TheScriptCanAskWhatIsInside) {
    Fixture f;
    ASSERT_TRUE(f.run(kDoor)) << lastError(f.vm);
    f.frame({ 0, 1, 0 });
    ASSERT_TRUE(f.run("n = zone.count(id); has = zone.has(id, 'player', 1) and 1 or 0; found = zone.find('door') == id and 1 or 0; "
                      "list = #zone.inside(id)"))
        << lastError(f.vm);
    EXPECT_EQ(globalNumber(f.vm, "n"), 1);
    EXPECT_EQ(globalNumber(f.vm, "has"), 1);
    EXPECT_EQ(globalNumber(f.vm, "found"), 1);
    EXPECT_EQ(globalNumber(f.vm, "list"), 1);
}

TEST(ScriptZones, ATrackedThingIsWatchedFromItsFunction) {
    Fixture f;
    ASSERT_TRUE(f.run("hits = 0; at = Vec(9, 1, 0); zone.track('enemy', 5, function() return at end); "
                      "zone.add{ pos = Vec(0, 1, 0), size = Vec(2, 2, 2), who = 'enemy', onEnter = function() hits = hits + 1 end }"))
        << lastError(f.vm);
    f.frame({ 0, 1, 0 }); // the player is in it, but only enemies count
    EXPECT_EQ(globalNumber(f.vm, "hits"), 0);
    ASSERT_TRUE(f.run("at = Vec(0, 1, 0)")) << lastError(f.vm);
    f.frame({ 0, 1, 0 });
    EXPECT_EQ(globalNumber(f.vm, "hits"), 1);
}

TEST(ScriptZones, ASetZoneMovesAndAZoneGoesWithItsScript) {
    Fixture f;
    ASSERT_TRUE(f.run(kDoor, "level.lua")) << lastError(f.vm);
    f.frame({ 0, 1, 0 });
    ASSERT_EQ(f.zones.set().size(), 1u);
    ASSERT_TRUE(f.run("zone.set(zone.find('door'), { pos = Vec(50, 1, 0) })", "level.lua")) << lastError(f.vm);
    f.frame({ 0, 1, 0 });
    EXPECT_EQ(globalNumber(f.vm, "left", "level.lua"), 1);
    f.vm.unload("level.lua");
    EXPECT_EQ(f.zones.set().size(), 0u);
}

TEST(ScriptZones, WrongCallsSayWhatIsWrong) {
    Fixture f;
    EXPECT_FALSE(f.run("zone.add{ shape = 'cube' }"));
    EXPECT_NE(lastError(f.vm).find("shape"), std::string::npos) << lastError(f.vm);
    EXPECT_FALSE(f.run("zone.set(99, {})"));
    EXPECT_NE(lastError(f.vm).find("no zone"), std::string::npos) << lastError(f.vm);
    EXPECT_FALSE(f.run("zone.remove(99)"));
}

TEST(ScriptZones, TheEditorsZonesLiveWithoutAScript) {
    Fixture f;
    ZoneEdits e;
    ZoneDesc d;
    d.name = "pad";
    d.position = { 0, 1, 0 };
    d.size = { 2, 2, 2 };
    e.added.push_back(d);
    f.zones.setEdits(e);
    ASSERT_EQ(f.zones.set().size(), 1u);
    f.frame({ 0, 1, 0 });
    EXPECT_EQ(f.zones.entered(f.zones.set().find("pad")), 1u);
    // A script's zone by an edited name takes the edit.
    ZoneEdits c;
    ZoneDesc moved;
    moved.name = "door";
    moved.position = { 30, 1, 0 };
    moved.size = { 2, 2, 2 };
    c.changed["door"] = moved;
    f.zones.setEdits(c);
    ASSERT_TRUE(f.run(kDoor)) << lastError(f.vm);
    f.frame({ 0, 1, 0 });
    EXPECT_EQ(globalNumber(f.vm, "entered"), 0) << "the door is at x = 30 now";
}
