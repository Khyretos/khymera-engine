// wire.* in Lua and zones as wire things (khy/ScriptWires.h, docs/WIRES.md).
#include "khy/ScriptVM.h"
#include "khy/ScriptWires.h"
#include "khy/ScriptZones.h"

#include <gtest/gtest.h>
#include <lua.h>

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

struct Fixture {
    ScriptVM vm;
    ScriptZones zones;
    ScriptWires wires;
    Fixture() {
        zones.bind(vm);
        wires.bind(vm, zones);
        vm.onUnload = [this](const std::string& source) {
            zones.release(source);
            wires.release(source);
        };
    }
    bool run(const std::string& code, const std::string& source = "console") { return vm.runString(code, source); }
    void frame(glm::vec3 playerAt) {
        std::vector<ZoneSubject> subjects{ { "player", 1, playerAt } };
        zones.tracked(vm, subjects);
        zones.update(1.0f / 60.0f, vm, subjects);
        wires.update(1.0f / 60.0f, vm, zones);
    }
};

WireSet oneWire(const std::string& from, const std::string& output, const std::string& to, const std::string& input) {
    WireSet s;
    Wire w;
    w.from = from;
    w.output = output;
    w.to = to;
    w.input = input;
    s.wires.push_back(w);
    return s;
}

} // namespace

TEST(ScriptWires, AWireFromTheSceneRunsAThingsInput) {
    Fixture f;
    f.wires.setWires(oneWire("button", "onPress", "door", "open"));
    ASSERT_TRUE(f.run("opened = 0\nwire.thing{name='door', inputs={open=function() opened = opened + 1 end}}\nwire.thing{name='button', outputs={'onPress'}}"));
    ASSERT_TRUE(f.run("n = wire.fire('button', 'onPress')"));
    EXPECT_EQ(globalNumber(f.vm, "opened"), 1);
    EXPECT_EQ(globalNumber(f.vm, "n"), 1);
}

TEST(ScriptWires, AZoneIsAThingAndItsEnterFiresTheWire) {
    Fixture f;
    f.wires.setWires(oneWire("pad", "onEnter", "door", "open"));
    ASSERT_TRUE(f.run("opened = 0\nwire.thing{name='door', inputs={open=function() opened = opened + 1 end}}\nzone.add{name='pad', pos=Vec(0,1,0), size=Vec(2,2,2), who='player'}"));
    f.frame({ 10, 0, 10 });
    EXPECT_EQ(globalNumber(f.vm, "opened"), 0);
    f.frame({ 0, 1, 0 });
    f.frame({ 0, 1, 0 });
    EXPECT_EQ(globalNumber(f.vm, "opened"), 1);
}

TEST(ScriptWires, ADisableInputSwitchesAZoneOff) {
    Fixture f;
    ASSERT_TRUE(f.run("entered = 0\nzone.add{name='pad', pos=Vec(0,1,0), size=Vec(2,2,2), who='player', onEnter=function() entered = entered + 1 end}"));
    f.frame({ 10, 0, 10 });
    ASSERT_TRUE(f.run("ok = wire.send('pad', 'disable')"));
    f.frame({ 0, 1, 0 });
    EXPECT_EQ(globalNumber(f.vm, "entered"), 0);
    ASSERT_TRUE(f.run("wire.send('pad', 'enable')"));
    f.frame({ 0, 1, 0 });
    f.frame({ 0, 1, 0 });
    EXPECT_EQ(globalNumber(f.vm, "entered"), 1);
}

TEST(ScriptWires, UnhandledInputsReachTheWireHookAndListenersRun) {
    Fixture f;
    f.wires.setWires(oneWire("a", "out", "ghost", "poke"));
    ASSERT_TRUE(f.run("hooked, listened = 0, 0\nhook.Add('Wire', 't', function(e) hooked = hooked + 1; who = e.to .. '.' .. e.input end)\nwire.thing{name='a', outputs={'out'}}\nwire.on('a', 'out', function() listened = listened + 1 end)\nwire.fire('a', 'out')"));
    EXPECT_EQ(globalNumber(f.vm, "hooked"), 1);
    EXPECT_EQ(globalNumber(f.vm, "listened"), 1);
}
