// thing.* in Lua and the real objects parts make (khy/ScriptParts.h, docs/PARTS.md).
#include "TestEnv.h"
#include "khy/ScriptParts.h"
#include "khy/Parts.h"
#include "khy/ScriptVM.h"
#include "khy/ScriptZones.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <filesystem>
#include <fstream>
#include <iterator>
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
std::string globalString(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
    lua_pop(vm.state(), 2);
    return v;
}

struct Fixture {
    ScriptVM vm;
    ScriptZones zones;
    ScriptParts things;
    int bodiesMade = 0, bodiesMoved = 0, bodiesRemoved = 0;
    ScriptParts::World::Body lastBody;
    int lights = 0, lightRemoved = 0, models = 0, modelsRemoved = 0;
    glm::vec3 lastLightAt{ 0.0f };
    float lastIntensity = 0.0f;
    Fixture() {
        zones.bind(vm);
        things.bind(vm);
        ScriptParts::World w;
        w.zones = &zones;
        w.addLight = [this](const ScriptLights::Desc& d) {
            ++lights;
            lastLightAt = d.position;
            lastIntensity = d.intensity;
            return lights;
        };
        w.setLight = [this](int, const ScriptLights::Desc& d) {
            lastLightAt = d.position;
            lastIntensity = d.intensity;
        };
        w.removeLight = [this](int) { ++lightRemoved; };
        w.spawnModel = [this](const std::string&, const glm::mat4&) { return uint32_t(++models); };
        w.removeModel = [this](uint32_t) { ++modelsRemoved; };
        w.addBody = [this](const ScriptParts::World::Body& b) {
            lastBody = b;
            return uint32_t(++bodiesMade);
        };
        w.moveBody = [this](uint32_t, const ScriptParts::World::Body& b) {
            lastBody = b;
            ++bodiesMoved;
        };
        w.removeBody = [this](uint32_t) { ++bodiesRemoved; };
        things.attach(w);
        vm.onUnload = [this](const std::string& s) { things.release(s); };
    }
    bool run(const std::string& code, const std::string& source = "console") { return vm.runString(code, source); }
    std::string error() const { return vm.errors().empty() ? std::string() : vm.errors().back().message; }
};

} // namespace

TEST(ScriptParts, PartsMakeTheRealZoneAndLightAtTheTransformAndFollowIt) {
    Fixture f;
    ASSERT_TRUE(f.run("id = thing.create{name='lamp', parts={transform={pos=Vec(1,2,3)}, light={intensity=3}, zone={size=Vec(2,2,2), who='player'}}}")) << f.error();
    EXPECT_EQ(f.lights, 1);
    EXPECT_EQ(f.lastLightAt, glm::vec3(1, 2, 3));
    EXPECT_FLOAT_EQ(f.lastIntensity, 3.0f);
    ASSERT_EQ(f.zones.set().size(), 1u);
    const ZoneDesc* z = f.zones.set().get(f.zones.set().ids().front());
    EXPECT_EQ(z->position, glm::vec3(1, 2, 3));
    EXPECT_EQ(z->name, "lamp");
    EXPECT_EQ(z->who, "player");
    ASSERT_TRUE(f.run("thing.set(id, 'transform', 'pos', Vec(5, 0, 0))")) << f.error();
    EXPECT_EQ(f.lastLightAt, glm::vec3(5, 0, 0)) << "the light followed the transform";
    EXPECT_EQ(f.zones.set().get(f.zones.set().ids().front())->position, glm::vec3(5, 0, 0));
    ASSERT_TRUE(f.run("thing.set(id, 'zone', 'enabled', false)")) << f.error();
    EXPECT_FALSE(f.zones.set().get(f.zones.set().ids().front())->enabled);
    ASSERT_TRUE(f.run("thing.remove(id, 'light')"));
    EXPECT_EQ(f.lightRemoved, 1);
    ASSERT_TRUE(f.run("thing.destroy(id)"));
    EXPECT_EQ(f.zones.set().size(), 0u) << "the zone went with the thing";
}

TEST(ScriptParts, BodyPartMakesPhysicsBodyThatFollowsAndIsRemade) {
    Fixture f;
    ASSERT_TRUE(f.run("id = thing.create{name='crate', parts={transform={pos=Vec(1,2,3)}, body={shape='sphere', size=Vec(0.5,0.5,0.5), mass=4}}}")) << f.error();
    EXPECT_EQ(f.bodiesMade, 1);
    EXPECT_EQ(f.lastBody.shape, "sphere");
    EXPECT_EQ(f.lastBody.pos, glm::vec3(1, 2, 3));
    EXPECT_FLOAT_EQ(f.lastBody.mass, 4.0f);
    ASSERT_TRUE(f.run("thing.set(id, 'transform', 'pos', Vec(5, 0, 0))")) << f.error();
    EXPECT_EQ(f.bodiesMade, 1) << "moving does not make a new body";
    EXPECT_EQ(f.bodiesMoved, 1);
    EXPECT_EQ(f.lastBody.pos, glm::vec3(5, 0, 0));
    ASSERT_TRUE(f.run("thing.set(id, 'body', 'mass', 9)")) << f.error();
    EXPECT_EQ(f.bodiesMade, 2) << "a new mass makes the body again";
    EXPECT_EQ(f.bodiesRemoved, 1);
    ASSERT_TRUE(f.run("thing.remove(id, 'body')"));
    EXPECT_EQ(f.bodiesRemoved, 2);
    ASSERT_TRUE(f.run("thing.add(id, 'body', {static=true})")) << f.error();
    EXPECT_TRUE(f.lastBody.isStatic);
    ASSERT_TRUE(f.run("thing.destroy(id)"));
    EXPECT_EQ(f.bodiesRemoved, 3) << "the body went with the thing";
}

TEST(ScriptParts, PartsComeAndGoWhileRunningAndQueriesFindThings) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
      door = thing.create{name='door', parts={transform={pos=Vec(0,1,4)}, zone={}}}
      crate = thing.create{name='crate', parts={model={asset='models/crate.glb'}}}
      thing.register{name='flammable', tip='Burns', fields={{name='burn', type='float', default=0, min=0, max=1, sync=8, tip='0 safe, 1 on fire'}}}
      ok = thing.add(door, 'flammable')
      thing.add(door, 'state', {line='Locked.'})
      thing.set(door, 'flammable', 'burn', 5)
      burn = thing.get(door, 'flammable', 'burn')
      line = thing.get(door, 'state', 'line')
      both = #thing.query{'flammable', 'zone'}
      onlyModel = #thing.query{'model'}
      found = thing.find('crate')
      none = thing.find('nobody')
      kinds = #thing.kinds()
    )")) << f.error();
    EXPECT_EQ(globalNumber(f.vm, "burn"), 1.0) << "clamped to the field's range";
    EXPECT_EQ(globalString(f.vm, "line"), "Locked.");
    EXPECT_EQ(globalNumber(f.vm, "both"), 1);
    EXPECT_EQ(globalNumber(f.vm, "onlyModel"), 1);
    EXPECT_EQ(f.models, 1);
    EXPECT_GE(globalNumber(f.vm, "kinds"), 7) << "the builtin ones and the one registered";
    EXPECT_FALSE(f.run("thing.set(door, 'flammable', 'burn', 'lots')"));
    EXPECT_FALSE(f.run("thing.create{parts={teleporter={}}}"));
    EXPECT_NE(f.error().find("teleporter"), std::string::npos);
    EXPECT_TRUE(f.run("remove = thing.remove(door, 'flammable'); has = thing.has(door, 'flammable')"));
    EXPECT_EQ(globalNumber(f.vm, "has"), 0);
}

TEST(ScriptParts, ThingsGoWhenTheirScriptUnloads) {
    Fixture f;
    ASSERT_TRUE(f.run("thing.create{name='mine', parts={zone={}}}", "level.lua"));
    EXPECT_EQ(f.things.store().size(), 1u);
    f.vm.unload("level.lua");
    EXPECT_EQ(f.things.store().size(), 0u);
    EXPECT_EQ(f.zones.set().size(), 0u);
}

TEST(ScriptParts, ReloadingTheFileReplacesFileThingsAndKeepsScriptThings) {
    Fixture f;
    const std::string file = (khy_test::tempRoot() / "khy_things_reload.json").string();
    ASSERT_TRUE(f.run("a = thing.create{name='lamp', parts={transform={pos=Vec(1,2,3)}, light={intensity=3}}}")) << f.error();
    // pretend that thing came from the file (no script made it)
    ASSERT_TRUE(f.things.save(file));
    f.things.release("console"); // the console's thing goes
    ASSERT_TRUE(f.things.load(file));
    EXPECT_EQ(f.things.store().size(), 1u);
    ASSERT_TRUE(f.run("mine = thing.create{name='mine', parts={transform={}}}")) << f.error();
    // the file changes on disk: lamp 8 m further, plus a crate
    {
        parts::Store other;
        const parts::ThingId lamp = other.create("lamp");
        other.addPart(lamp, "transform", { { "pos", glm::vec3(9, 2, 3) } });
        other.addPart(lamp, "light", {});
        const parts::ThingId crate = other.create("crate");
        other.addPart(crate, "transform", {});
        ASSERT_TRUE(other.save(file));
    }
    std::string why;
    ASSERT_TRUE(f.things.reloadFile(file, &why)) << why;
    EXPECT_NE(f.things.store().find("mine"), 0u) << "a script's thing stays";
    EXPECT_NE(f.things.store().find("crate"), 0u);
    EXPECT_NE(f.things.store().find("lamp"), 0u);
    {
        std::ofstream out(file);
        out << "not json";
    }
    const size_t before = f.things.store().size();
    EXPECT_FALSE(f.things.reloadFile(file, &why));
    EXPECT_EQ(f.things.store().size(), before) << "a broken file changes nothing";
    std::filesystem::remove(file);
}

// Row 101: the cookbook recipe itself runs and builds its three kinds of object from parts, with a part added and one
// removed while it runs, and the query by parts finds what can burn.
TEST(ScriptParts, TheCookbookRecipeBuildsItsThreeKindsFromParts) {
    std::ifstream in(std::string(KHY_SOURCE_DIR) + "/docs/cookbook/recipes/parts_kinds.lua");
    ASSERT_TRUE(in) << "docs/cookbook/recipes/parts_kinds.lua";
    const std::string code((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Fixture f;
    ASSERT_TRUE(f.run(code, "parts_kinds.lua")) << f.error();
    const parts::Store& s = f.things.store();
    ASSERT_EQ(s.size(), 3u);
    const parts::ThingId lamp = s.find("lamp"), door = s.find("door"), barrel = s.find("barrel");
    ASSERT_TRUE(lamp && door && barrel);
    EXPECT_TRUE(s.hasPart(lamp, "transform") && s.hasPart(lamp, "light"));
    EXPECT_FALSE(s.hasPart(lamp, "flammable"));
    EXPECT_TRUE(s.hasPart(door, "zone") && s.hasPart(door, "flammable"));
    EXPECT_FALSE(s.hasPart(door, "state")) << "the burning door stopped talking: a part removed while running";
    EXPECT_TRUE(s.hasPart(barrel, "model") && s.hasPart(barrel, "body") && s.hasPart(barrel, "flammable"));
    EXPECT_EQ(s.with({ "flammable", "transform" }).size(), 2u);
    EXPECT_EQ(f.lights, 1);
    EXPECT_EQ(f.models, 1);
    EXPECT_EQ(f.bodiesMade, 1);
    EXPECT_EQ(f.zones.set().size(), 1u);
}
