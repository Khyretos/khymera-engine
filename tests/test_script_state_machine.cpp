// fsm.* in Lua (khy/ScriptStateMachine.h): state machines whose states run Lua functions.
#include "TestEnv.h"
#include "khy/LuaAux.h"
#include "khy/NodeGraph.h"
#include "khy/ScriptBehavior.h"
#include "khy/ScriptStateMachine.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace khy;

namespace {

std::string globalString(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
    lua_pop(vm.state(), 2);
    return v;
}
double globalNumber(ScriptVM& vm, const char* name, const std::string& source = "console") {
    vm.pushEnv(source);
    lua_getfield(vm.state(), -1, name);
    const double v = lua_tonumber(vm.state(), -1);
    lua_pop(vm.state(), 2);
    return v;
}
std::string lastError(const ScriptVM& vm) { return vm.errors().empty() ? std::string() : vm.errors().back().message; }

struct Fixture {
    ScriptVM vm;
    ScriptStateMachine fsm;
    std::vector<std::string> played;
    Fixture() {
        fsm.bind(vm);
        vm.onUnload = [this](const std::string& source) { fsm.release(source); };
        fsm.playAnimation = [this](uint64_t model, const fsm::State& s, const fsm::AnimLayerSpec* layer) {
            played.push_back(std::to_string(model) + ":" + s.anim + (layer ? "@" + std::to_string(layer->index) : std::string()));
        };
    }
    bool run(const std::string& code, const std::string& source = "console") { return vm.runString(code, source); }
};

} // namespace

TEST(ScriptStateMachine, StatesRunLuaFunctions) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        log = ""
        m = fsm.create({ states = {
            { name = "Idle", on = { see = "Chase" },
              enter = function(m, s) log = log .. "+" .. s end, exit = function(m, s) log = log .. "-" .. s end },
            { name = "Chase", on = { lost = "Idle" }, enter = function(m, s) log = log .. "+" .. s end,
              update = function(m, dt) ticks = (ticks or 0) + 1 end } } }, { auto = false })
        fsm.send(m, "see")
        fsm.update(m, 0.1)
        fsm.update(m, 0.1)
        where = fsm.state(m)
        inChase = fsm.is(m, "Chase")
    )")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "log"), "+Idle-Idle+Chase");
    EXPECT_EQ(globalString(f.vm, "where"), "Chase");
    EXPECT_EQ(globalNumber(f.vm, "ticks"), 2.0);
}

TEST(ScriptStateMachine, DefineOnceCreateMany) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        fsm.define("guard", { states = {
            { name = "Calm", on = { alarm = "Alert" } },
            { name = "Alert", after = 2, go = "Calm" } } })
        a = fsm.create("guard")
        b = fsm.create("guard")
        fsm.send(a, "alarm")
        sa, sb = fsm.state(a), fsm.state(b)
    )")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "sa"), "Alert");
    EXPECT_EQ(globalString(f.vm, "sb"), "Calm");
    f.fsm.update(2.5f); // auto machines step every frame
    ASSERT_TRUE(f.run("sa = fsm.state(a)"));
    EXPECT_EQ(globalString(f.vm, "sa"), "Calm");
    EXPECT_EQ(f.fsm.machineCount(), 2u);
}

TEST(ScriptStateMachine, GuardsAsFunctionsNamedConditionsAndTheBlackboard) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        hp = 100
        fsm.condition("hurt", function(m) return hp < 30 end)
        m = fsm.create({ states = {
            { name = "Fight", always = { { to = "Flee", when = "hurt" }, { to = "Win", key = "enemies", op = "==", value = 0 } } },
            { name = "Flee", always = { { to = "Fight", when = function(m) return hp > 60 end } } },
            { name = "Win" } } }, { auto = false })
        fsm.set(m, "enemies", 3)
        fsm.update(m, 0.1); s1 = fsm.state(m)
        hp = 20
        fsm.update(m, 0.1); s2 = fsm.state(m)
        hp = 80
        fsm.update(m, 0.1); s3 = fsm.state(m)
        fsm.set(m, "enemies", 0)
        fsm.update(m, 0.1); s4 = fsm.state(m)
        left = fsm.get(m, "enemies")
    )")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "s1"), "Fight");
    EXPECT_EQ(globalString(f.vm, "s2"), "Flee");
    EXPECT_EQ(globalString(f.vm, "s3"), "Fight");
    EXPECT_EQ(globalString(f.vm, "s4"), "Win");
    EXPECT_EQ(globalNumber(f.vm, "left"), 0.0);
}

TEST(ScriptStateMachine, HierarchyParallelPushPop) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        m = fsm.create({ states = {
            { name = "Play", history = "deep", states = {
                { name = "Body", parallel = true, states = {
                    { name = "Legs", states = { { name = "Stand", on = { move = "Run" } }, { name = "Run" } } },
                    { name = "Arms", states = { { name = "Empty", on = { aim = "Aim" } }, { name = "Aim" } } } } } } },
            { name = "Menu", on = { back = { pop = true } } } },
            transitions = { { from = "*", event = "pause", push = "Menu" } } }, { auto = false })
        fsm.send(m, "move"); fsm.send(m, "aim")
        s1 = fsm.state(m)
        fsm.send(m, "pause"); s2 = fsm.state(m)
        fsm.send(m, "back"); s3 = fsm.state(m)
        fsm.go(m, "Stand"); s4 = fsm.state(m)
        fsm.push(m, "Menu"); popped = fsm.pop(m); s5 = fsm.state(m)
    )")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "s1"), "Play.Body.Legs.Run | Play.Body.Arms.Aim");
    EXPECT_EQ(globalString(f.vm, "s2"), "Menu");
    EXPECT_EQ(globalString(f.vm, "s3"), "Play.Body.Legs.Run | Play.Body.Arms.Aim");
    EXPECT_EQ(globalString(f.vm, "s4"), "Play.Body.Legs.Stand | Play.Body.Arms.Aim");
    EXPECT_EQ(globalString(f.vm, "s5"), "Play.Body.Legs.Stand | Play.Body.Arms.Aim");
}

TEST(ScriptStateMachine, StateChangedHookTellsGraphsAndScripts) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        changes = ""
        hook.Add("StateChanged", "t", function(e) changes = changes .. e.from .. ">" .. e.state .. "@" .. tostring(e.thing) .. ";" end)
        m = fsm.create({ states = { { name = "A", on = { n = "B" } }, { name = "B", after = 1, go = "A" } } }, { thing = 7 })
        fsm.send(m, "n")
        fsm.send(m, "nothing-listens")
    )")) << lastError(f.vm);
    f.fsm.update(1.5f); // from the module (no Lua caller): through hook.Run
    EXPECT_EQ(globalString(f.vm, "changes"), ">A@7;A>B@7;B>A@7;");
}

TEST(ScriptStateMachine, ModelsPlayEachStatesAnim) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        m = fsm.create({ states = { { name = "Walk", anim = "Walk_Loop", on = { jump = "Jump" } }, { name = "Jump", anim = "Jump", loop = false } } },
                       { model = 42 })
        fsm.send(m, "jump")
    )")) << lastError(f.vm);
    ASSERT_EQ(f.played.size(), 2u);
    EXPECT_EQ(f.played[0], "42:Walk_Loop");
    EXPECT_EQ(f.played[1], "42:Jump");
}

TEST(ScriptStateMachine, SendsFromInsideAStateWaitTheirTurn) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        seen = ""
        m = fsm.create({ states = {
            { name = "A", on = { go = "B" } },
            { name = "B", on = { go = "C" }, enter = function(m) seen = seen .. "B:" .. fsm.state(m) .. ";"; fsm.send(m, "go") end },
            { name = "C" } } }, { auto = false })
        fsm.send(m, "go")
        final = fsm.state(m)
    )")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "seen"), "B:B;");
    EXPECT_EQ(globalString(f.vm, "final"), "C");
}

TEST(ScriptStateMachine, SaveAndLoad) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        spec = { states = { { name = "A", on = { n = "B" } }, { name = "B" } } }
        m = fsm.create(spec, { auto = false })
        fsm.send(m, "n"); fsm.set(m, "gold", 5)
        saved = fsm.save(m)
        m2 = fsm.create(spec, { auto = false })
        ok = fsm.load(m2, saved)
        s2, gold = fsm.state(m2), fsm.get(m2, "gold")
        bad, why = fsm.load(m2, "not json")
    )")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "s2"), "B");
    EXPECT_EQ(globalNumber(f.vm, "gold"), 5.0);
    EXPECT_EQ(globalString(f.vm, "why"), "not valid JSON");
}

TEST(ScriptStateMachine, JsonTextAndSpec) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        fsm.define("door", [[{ "states": [ { "name": "Shut", "on": { "open": "Open" } }, { "name": "Open", "on": { "close": "Shut" } } ] }]])
        d = fsm.create("door")
        fsm.send(d, "open")
        s = fsm.state(d)
        text = fsm.spec("door")
    )")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "s"), "Open");
    EXPECT_NE(globalString(f.vm, "text").find("\"Shut\""), std::string::npos);
}

TEST(ScriptStateMachine, ErrorsAreClear) {
    Fixture f;
    EXPECT_FALSE(f.run(R"(fsm.create({ states = { { name = "A", on = { x = "Nope" } } } }))"));
    EXPECT_NE(lastError(f.vm).find("no state 'Nope'"), std::string::npos) << lastError(f.vm);
    EXPECT_FALSE(f.run(R"(fsm.create("never-defined"))"));
    EXPECT_NE(lastError(f.vm).find("no machine called"), std::string::npos) << lastError(f.vm);
    EXPECT_FALSE(f.run(R"(m = fsm.create({ states = { { name = "A", enter = function() error("boom") end } } }))"));
    EXPECT_NE(lastError(f.vm).find("boom"), std::string::npos) << lastError(f.vm);
    EXPECT_EQ(f.fsm.machineCount(), 0u); // the failed one is gone
    ASSERT_TRUE(f.run(R"(m = fsm.create({ states = { { name = "A" } } }))"));
    EXPECT_FALSE(f.run(R"(fsm.go(m, "Z"))"));
    EXPECT_NE(lastError(f.vm).find("no state 'Z'"), std::string::npos) << lastError(f.vm);
    EXPECT_FALSE(f.run(R"(fsm.create({ states = { { name = "A", enter = 3 } } }))"));
    EXPECT_NE(lastError(f.vm).find("enter is a function"), std::string::npos) << lastError(f.vm);
    EXPECT_FALSE(f.run(R"(fsm.create({ states = { { name = "A", always = { { to = "A", when = "missing" } } } } }))"));
    EXPECT_NE(lastError(f.vm).find("no condition 'missing'"), std::string::npos) << lastError(f.vm);
}

TEST(ScriptStateMachine, MachinesGoWithTheirScript) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(fsm.define("shared", { states = { { name = "A", enter = function() end } } }); mine = fsm.create("shared"))", "a.lua"));
    ASSERT_TRUE(f.run(R"(theirs = fsm.create("shared"))", "b.lua"));
    EXPECT_EQ(f.fsm.machineCount(), 2u);
    f.vm.unload("a.lua"); // b's machine used a's functions: it goes too
    EXPECT_EQ(f.fsm.machineCount(), 0u);
    EXPECT_FALSE(f.run(R"(fsm.create("shared"))", "b.lua"));
}

TEST(ScriptStateMachine, TheNodeGraphGetsStateMachineNodes) {
    Fixture f;
    const NodeLibrary lib = NodeLibrary::fromApi(f.vm.apiFunctions(), f.vm.apiEvents());
    for (const char* type : { "call:fsm.create", "call:fsm.send", "call:fsm.go", "call:fsm.push", "call:fsm.pop", "event:StateChanged" })
        EXPECT_NE(lib.find(type), nullptr) << type;
    const NodeDef* is = lib.find("value:fsm.is");
    if (!is) is = lib.find("call:fsm.is");
    ASSERT_NE(is, nullptr);
    EXPECT_EQ(is->kind, NodeDef::Kind::Value);
}

#include "cookbook_recipes.h"

TEST(ScriptStateMachine, TheGuardRecipeRuns) {
    // docs/cookbook/recipes/guard_states.lua on a stand-in world: a guard
    // that doesn't move and a player we place by hand.
    const char* lua = nullptr;
    for (const CookbookRecipe& r : kCookbookRecipes)
        if (std::string(r.path) == "guard_states.lua") lua = r.lua;
    ASSERT_NE(lua, nullptr);
    Fixture f;
    const std::string stubs = R"(
        playerAt = Vec(20, 0, 20)
        physics = { box = function() return 1 end, position = function() return Vec(-3, 0.5, -1) end,
                    velocity = function() return Vec(0, 0, 0) end, setVelocity = function() end }
        player = { position = function() return playerAt end }
    )";
    ASSERT_TRUE(f.run(stubs + lua + "\nguardBrain = brain", "guard_states.lua")) << lastError(f.vm);
    ASSERT_EQ(f.fsm.machineCount(), 1u);
    auto state = [&f] {
        f.run("now = fsm.state(guardBrain)", "guard_states.lua");
        return globalString(f.vm, "now", "guard_states.lua");
    };
    EXPECT_EQ(state(), "Patrol.Walk");
    f.run("playerAt = Vec(-2, 0, -1)", "guard_states.lua");
    f.fsm.update(0.1f);
    EXPECT_EQ(state(), "Chase");
    f.run("fsm.send(guardBrain, 'stun')", "guard_states.lua");
    EXPECT_EQ(state(), "Stunned");
    f.fsm.update(1.0f);
    EXPECT_EQ(state(), "Stunned");
    f.fsm.update(0.6f);
    EXPECT_EQ(state(), "Chase"); // popped back to what it was doing
    f.run("playerAt = Vec(20, 0, 20)", "guard_states.lua");
    f.fsm.update(0.1f);
    EXPECT_EQ(state(), "Search");
    f.fsm.update(3.1f);
    EXPECT_EQ(state(), "Patrol.Walk");
}

// fsm.create("name") with no fsm.define finds the editor's saved machine (<folder>/<name>.fsm.json), and a save while it
// runs moves its machines onto the new arrows in the same state (coordinator 2026-11-28: the rival's plan editable live).
TEST(ScriptStateMachine, ASavedMachineIsFoundByNameAndItsSavesArePickedUp) {
    const std::filesystem::path dir = khy_test::tempRoot() / "khy_fsm_saved_test";
    std::filesystem::create_directories(dir);
    const std::filesystem::path file = dir / "guard.fsm.json";
    std::filesystem::remove(file);
    int saves = 0;
    auto save = [&](const char* text) {
        std::ofstream(file, std::ios::trunc) << text;
        // a different write time even on a coarse file system clock: each save 2 s after the last one's time (from
        // the write time each save got, the last two could land in the same second on Windows, n76)
        static std::filesystem::file_time_type first;
        if (saves == 0) first = std::filesystem::last_write_time(file);
        std::filesystem::last_write_time(file, first + std::chrono::seconds(2 * ++saves));
    };
    save(R"({"name":"guard","states":[{"name":"Rest"},{"name":"Chase"}],"transitions":[{"from":"Rest","event":"see","to":"Chase"}]})");
    Fixture f;
    f.fsm.machineFolders = [dir] { return std::vector<std::filesystem::path>{ dir / "missing", dir }; };
    ASSERT_TRUE(f.run(R"(
        m = fsm.create("guard")
        fsm.send(m, "see")
        where = fsm.state(m)
    )")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "where"), "Chase");
    // the editor saves a new arrow out of Chase: the running machine stays in Chase and takes it
    save(R"({"name":"guard","states":[{"name":"Rest"},{"name":"Chase"},{"name":"Fight"}],"transitions":[{"from":"Rest","event":"see","to":"Chase"},{"from":"Chase","event":"close","to":"Fight"}]})");
    f.fsm.update(0.6f);
    ASSERT_TRUE(f.run(R"(
        before = fsm.state(m)
        fsm.send(m, "close")
        after = fsm.state(m)
    )")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "before"), "Chase");
    EXPECT_EQ(globalString(f.vm, "after"), "Fight");
    // a broken save: the machine keeps the last good one
    save("{ not json");
    f.fsm.update(0.6f);
    ASSERT_TRUE(f.run(R"(fsm.go(m, "Rest") fsm.send(m, "see") again = fsm.state(m))")) << lastError(f.vm);
    EXPECT_EQ(globalString(f.vm, "again"), "Chase");
    // an unknown name says where it looked
    EXPECT_FALSE(f.run(R"(fsm.create("nobody"))"));
    EXPECT_NE(lastError(f.vm).find("animation/nobody.fsm.json"), std::string::npos) << lastError(f.vm);
    std::filesystem::remove_all(dir);
}

// G158: a machine whose parallel regions name animation layers plays each region's clips on its layer: Legs on the
// base layer, Arms on layer 1 (masked to the upper body), and an Arms state with no clip fades layer 1 out.
TEST(ScriptStateMachine, RegionsPlayTheirClipsOnTheirLayers) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(
        m = fsm.create({ states = {
            { name = "Body", parallel = true, states = {
                { name = "Legs", layer = 0, states = {
                    { name = "Idle", anim = "Idle", on = { move = "Walk" } },
                    { name = "Walk", anim = "Walk" } } },
                { name = "Arms", layer = { index = 1, mask = { "spine_01" }, weight = 0.8 }, states = {
                    { name = "Empty", on = { aim = "Aim" } },
                    { name = "Aim", anim = "Aim", on = { lower = "Empty" } } } } } } } }, { model = 7, auto = false })
        fsm.send(m, "move")
        fsm.send(m, "aim")
        fsm.send(m, "lower")
    )")) << lastError(f.vm);
    const std::vector<std::string> want{ "7:Idle@0", "7:@1", "7:Walk@0", "7:Aim@1", "7:@1" };
    EXPECT_EQ(f.played, want);
}

// A machine without layers plays plain clips, as before G158.
TEST(ScriptStateMachine, AMachineWithoutLayersPlaysPlainClips) {
    Fixture f;
    ASSERT_TRUE(f.run(R"(m = fsm.create({ states = { { name = "Idle", anim = "Idle" } } }, { model = 3, auto = false }))")) << lastError(f.vm);
    const std::vector<std::string> want{ "3:Idle" };
    EXPECT_EQ(f.played, want);
}

// G158: a state that names a behaviour tree runs it while the state is active (made on entering, ticked every step,
// freed on leaving), as Unreal's State Tree runs a task in a state.
TEST(ScriptStateMachine, AStateRunsItsBehaviourTreeWhileActive) {
    Fixture f;
    ScriptBehavior bt;
    bt.bind(f.vm);
    f.fsm.startBehaviour = [&bt](const std::string& name, std::string& error) { return bt.createDefined(name, error); };
    f.fsm.tickBehaviour = [&bt](int tree, float dt, std::string& error) { return bt.tickTree(tree, dt, nullptr, error); };
    f.fsm.stopBehaviour = [&bt](int tree) { bt.destroyTree(tree); };
    ASSERT_TRUE(f.run(R"(
        steps = 0
        bt.define("patrol", { "action", function(bb, dt) steps = steps + 1; bb.walked = steps; return "running" end })
        m = fsm.create({ states = {
            { name = "Patrol", behaviour = "patrol", on = { see = "Chase" } },
            { name = "Chase", on = { lost = "Patrol" } } } }, { auto = false })
        fsm.update(m, 0.1)
        fsm.update(m, 0.1)
        fsm.update(m, 0.1)
        during = bt.count()
        fsm.send(m, "see")
        fsm.update(m, 0.1)
        after = bt.count()
    )")) << lastError(f.vm);
    EXPECT_EQ(globalNumber(f.vm, "steps"), 3.0);
    EXPECT_EQ(globalNumber(f.vm, "during"), 1.0);
    EXPECT_EQ(globalNumber(f.vm, "after"), 0.0);
    ASSERT_EQ(f.fsm.machines().size(), 1u);
    EXPECT_TRUE(f.fsm.machines()[0].behaviours.empty());
}
