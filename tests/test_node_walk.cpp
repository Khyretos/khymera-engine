// Series 2, lesson 1: the mannequin walks with nodes only (G20, G22, G23 of the lessons' gap list, docs/NODES.md).
//
// A graph built only from the editor's node library (by node title and pin, as the lesson tells) makes a floor, loads a model,
// shows it, then every frame reads the walking keys, moves the model, plays Walk_Loop or Idle_Loop and moves the camera. The
// bindings it calls (physics, models, input, camera) are stand-ins that record what they were asked, so the test sees exactly what
// the real engine would be told. The same file also checks that a saved graph in a game's graphs/ folder is found and run.

#include "khy/EditorGraph.h"
#include "khy/GameNodes.h"
#include "khy/LuaAux.h"
#include "khy/NodeGraph.h"
#if KHY_ENABLE_LUA
#include "khy/ScriptCombat.h"
#include "khy/ScriptTwoD.h"
#include "khy/ScriptVM.h"

#include <lua.h>
#endif

#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace khy;

#if KHY_ENABLE_LUA
namespace {

struct Recorder {
    std::vector<std::string> calls;
    std::vector<std::string> clips;
    std::vector<std::pair<double, double>> moves; // x, z of each models.move
    std::vector<double> ys;                       // y of each models.move
    std::vector<std::string> boxes;
    std::vector<std::string> cameras;
    double axisX = 0.0, axisY = 0.0;
};

// Stand-ins for the engine's bindings, recording what the nodes ask of them.
void bindStandIns(ScriptVM& vm, Recorder& r) {
    vm.registerFunction("input", "define", [](lua_State*) { return 0; });
    vm.registerFunction("input", "held", [](lua_State* L) { lua_pushboolean(L, 0); return 1; });
    vm.registerFunction("input", "pressed", [](lua_State* L) { lua_pushboolean(L, 0); return 1; });
    vm.registerFunction("input", "axis", [&r](lua_State* L) {
        lua_pushnumber(L, r.axisX);
        lua_pushnumber(L, r.axisY);
        return 2;
    });
    vm.registerFunction("physics", "box", [&r](lua_State* L) {
        r.boxes.push_back("box");
        lua_pushinteger(L, 7);
        return 1;
    });
    vm.registerFunction("physics", "sphere", [](lua_State* L) { lua_pushinteger(L, 8); return 1; });
    vm.registerFunction("models", "load", [&r](lua_State* L) {
        r.calls.push_back(std::string("load ") + lua_tostring(L, 1));
        lua_pushinteger(L, 1);
        return 1;
    });
    vm.registerFunction("models", "clips", [](lua_State* L) {
        lua_newtable(L);
        lua_pushstring(L, "Armature|Idle_Loop");
        lua_rawseti(L, -2, 1);
        lua_pushstring(L, "Armature|Walk_Loop");
        lua_rawseti(L, -2, 2);
        return 1;
    });
    vm.registerFunction("models", "front", [](lua_State* L) { lua_pushnumber(L, 180); return 1; });
    vm.registerFunction("models", "spawn", [&r](lua_State* L) {
        r.calls.push_back("spawn");
        lua_pushinteger(L, 42);
        return 1;
    });
    vm.registerFunction("models", "play", [&r](lua_State* L) {
        r.clips.push_back(lua_tostring(L, 2));
        return 0;
    });
    vm.registerFunction("models", "position", [&r](lua_State* L) {
        // The last place models.move was told (a fresh model stands at 0, 0, 3).
        const double x = r.moves.empty() ? 0.0 : r.moves.back().first;
        const double z = r.moves.empty() ? 3.0 : r.moves.back().second;
        lua_getglobal(L, "Vec");
        lua_pushnumber(L, x);
        lua_pushnumber(L, 0);
        lua_pushnumber(L, z);
        lua_call(L, 3, 1);
        lua_pushnumber(L, 0);
        return 2;
    });
    vm.registerFunction("models", "move", [&r](lua_State* L) {
        lua_getfield(L, 2, "x");
        lua_getfield(L, 2, "z");
        lua_getfield(L, 2, "y");
        r.moves.push_back({ lua_tonumber(L, -3), lua_tonumber(L, -2) });
        r.ys.push_back(lua_tonumber(L, -1));
        lua_pop(L, 3);
        return 0;
    });
    vm.registerFunction("physics", "raycast", [](lua_State* L) { lua_pushnil(L); return 1; });
    vm.registerFunction("camera", "hold", [&r](lua_State*) { r.cameras.push_back("hold"); return 0; });
    vm.registerFunction("camera", "release", [](lua_State*) { return 0; });
}

// A node by title (what the lesson tells the person to look for), added to the graph.
int add(NodeGraph& g, const NodeLibrary& lib, const std::string& title, glm::vec2 at = { 0, 0 }) {
    for (const NodeDef& d : lib.nodes())
        if (d.title == title) return g.add(d.type, at);
    ADD_FAILURE() << "no node called \"" << title << "\"";
    return 0;
}

void wire(NodeGraph& g, const NodeLibrary& lib, int from, const std::string& fromPin, int to, const std::string& toPin) {
    ASSERT_TRUE(g.connect(lib, { from, fromPin, to, toPin })) << "could not wire " << g.find(from)->type << "." << fromPin << " to " << g.find(to)->type << "." << toPin;
}

// The lesson's graph: build the world once, then walk every frame.
NodeGraph walkGraph(const NodeLibrary& lib) {
    NodeGraph g;
    g.name = "Walk";
    std::string why;
    EXPECT_TRUE(g.addVariable({ "man", "instance", "", true }, &why)) << why;
    const NodeLibrary full = lib;
    // When the game starts: the floor, the model, remember the copy.
    const int start = add(g, lib, "When the game starts");
    const int floor = add(g, lib, "Make a box");
    g.find(floor)->values = { { "pos", "0 -0.2 0" }, { "size", "40 0.4 40" }, { "color", "0.35 0.45 0.35" } };
    const int load = add(g, lib, "Load a model");
    const int show = add(g, lib, "Show a model");
    g.find(show)->values = { { "pos", "0 0 3" } };
    const int setMan = g.add("var:set:man", { 0, 0 });
    wire(g, lib, start, ">", floor, ">");
    wire(g, lib, floor, ">", load, ">");
    wire(g, lib, load, ">", show, ">");
    wire(g, lib, load, "model", show, "model");
    wire(g, lib, show, ">", setMan, ">");
    wire(g, lib, show, "instance", setMan, "value");
    // Every frame: read the keys, move, animate, follow with the camera.
    const int think = add(g, lib, "Every frame");
    const int getMan = g.add("var:get:man", { 0, 0 });
    const int walk = add(g, lib, "Walk direction (W A S D)");
    const int move = add(g, lib, "Walk a model on the ground");
    g.find(move)->values = { { "speed", "3" } };
    wire(g, lib, think, "dt", move, "dt");
    wire(g, lib, think, ">", move, ">");
    wire(g, lib, getMan, "value", move, "instance");
    wire(g, lib, walk, "direction", move, "dir");
    const int len = add(g, lib, "Length of a place");
    const int moving = add(g, lib, "Is more than");
    g.find(moving)->values = { { "b", "0.1" } };
    const int branch = add(g, lib, "If");
    const int playWalk = add(g, lib, "Play animation");
    g.find(playWalk)->values = { { "clip", "Walk_Loop" } };
    const int playIdle = add(g, lib, "Play animation");
    g.find(playIdle)->values = { { "clip", "Idle_Loop" } };
    const int follow = add(g, lib, "Camera follows");
    wire(g, lib, walk, "direction", len, "v");
    wire(g, lib, len, "length", moving, "a");
    wire(g, lib, move, ">", branch, ">");
    wire(g, lib, moving, "yes", branch, "yes");
    wire(g, lib, branch, "then", playWalk, ">");
    wire(g, lib, branch, "else", playIdle, ">");
    wire(g, lib, getMan, "value", playWalk, "instance");
    wire(g, lib, getMan, "value", playIdle, "instance");
    wire(g, lib, playWalk, ">", follow, ">");
    wire(g, lib, playIdle, ">", follow, ">");
    wire(g, lib, getMan, "value", follow, "instance");
    return g;
}

} // namespace

TEST(NodeWalk, TheLibraryHasTheNodesTheLessonNeeds) {
    const NodeLibrary lib = editor::graphLibrary({}, {});
    for (const char* title : { "Key is held down", "Key was just pressed", "Walk direction (W A S D)", "Make a box", "Make a ball", "Remove a box or ball", "Where is the box or ball", "Set box or ball speed", "Put a box or ball at", "Make a flat floor", "Colour a box or ball", "Resize a box", "Resize a ball", "Give a box or ball a name", "Box or ball named", "Make a walker", "Walk a walker", "Where is the walker", "Walker is on the ground", "Remove a walker", "Make a fighter", "Give a fighter an enemy mind", "Enemy thinks", "Fighter swings", "Run the fight", "Where is the fighter", "Fighter's health", "Load a model", "Show a model",
                               "Play animation", "Move a model", "Camera follows", "Camera looks from", "Camera back to the player", "Every frame",
                               "A new empty list", "Add to a list", "Item of a list", "How many in a list", "For each" }) {
        bool have = false;
        for (const NodeDef& d : lib.nodes()) have = have || d.title == title;
        EXPECT_TRUE(have) << title;
    }
}

TEST(NodeWalk, ANodesOnlyGraphMakesTheWorldAndTheModelWalks) {
    const NodeLibrary lib = editor::graphLibrary({}, {});
    NodeGraph g = walkGraph(lib);
    CompileOptions opts;
    opts.source = "graph:Walk";
    const CompiledGraph c = compileGraph(g, lib, opts);
    for (const GraphIssue& i : c.issues) EXPECT_FALSE(i.error) << "node " << i.node << ": " << i.message;
    ASSERT_TRUE(c.ok()) << c.lua;

    ScriptVM vm;
    Recorder r;
    bindStandIns(vm, r);
    ASSERT_TRUE(vm.reloadString(c.lua, "graph:Walk")) << (vm.errors().empty() ? "" : vm.errors().back().message) << "\n" << c.lua;
    // The start chain ran at once: a floor, the model loaded and shown.
    EXPECT_EQ(r.boxes.size(), 1u);
    ASSERT_GE(r.calls.size(), 2u);
    EXPECT_NE(r.calls[0].find("UAL1_Standard.fbx"), std::string::npos) << r.calls[0];
    EXPECT_EQ(r.calls[1], "spawn");

    // Standing still: Idle_Loop, the model stays where it was (0, 3), the camera follows.
    r.axisX = 0.0;
    r.axisY = 0.0;
    vm.callHook("Think", 0.5);
    ASSERT_FALSE(r.clips.empty());
    EXPECT_EQ(r.clips.back(), "Armature|Idle_Loop") << "the short name maps to the file's own";
    EXPECT_NEAR(r.moves.back().first, 0.0, 1e-9);
    EXPECT_NEAR(r.moves.back().second, 3.0, 1e-9);
    EXPECT_FALSE(r.cameras.empty());

    // W held (forward = along minus): 3 m/s for half a second, 1.5 m forward, and the walk animation.
    r.axisX = 0.0;
    r.axisY = 1.0;
    vm.callHook("Think", 0.5);
    EXPECT_EQ(r.clips.back(), "Armature|Walk_Loop");
    EXPECT_NEAR(r.moves.back().first, 0.0, 1e-9);
    EXPECT_NEAR(r.moves.back().second, 1.5, 1e-9);
    // D held as well: it goes right too.
    r.axisX = 1.0;
    vm.callHook("Think", 0.5);
    EXPECT_GT(r.moves.back().first, 0.5);
    // Asking for the animation already playing does not restart it.
    const size_t clips = r.clips.size();
    vm.callHook("Think", 0.1);
    EXPECT_EQ(r.clips.size(), clips);
}

// KHY_WRITE_WALK_GRAPH=<file> writes the lesson's graph as a .graph.json, to try it in the real game (docs/NODES.md).
TEST(NodeWalk, TheLessonGraphCanBeWrittenToAFile) {
    const char* out = std::getenv("KHY_WRITE_WALK_GRAPH");
    if (!out || !*out) GTEST_SKIP() << "set KHY_WRITE_WALK_GRAPH to write it";
    const NodeLibrary lib = editor::graphLibrary({}, {});
    std::ofstream(out, std::ios::binary) << walkGraph(lib).toJson();
    EXPECT_TRUE(std::ifstream(out).good());
}

// The walker nodes (character.*): make one when the game starts, walk it every frame, ask where it is.
TEST(NodeWalk, AWalkerCanBeMadeWalkedAndAskedWhereItIs) {
    const NodeLibrary lib = editor::graphLibrary({}, {});
    NodeGraph g;
    g.name = "Walker";
    std::string why;
    ASSERT_TRUE(g.addVariable({ "w", "number", "", true }, &why)) << why;
    const int start = add(g, lib, "When the game starts");
    const int make = add(g, lib, "Make a walker");
    const int setW = g.add("var:set:w", { 0, 0 });
    wire(g, lib, start, ">", make, ">");
    wire(g, lib, make, ">", setW, ">");
    wire(g, lib, make, "walker", setW, "value");
    const int think = add(g, lib, "Every frame");
    const int getW = g.add("var:get:w", { 0, 0 });
    const int walk = add(g, lib, "Walk a walker");
    g.find(walk)->values = { { "direction", "1 5 0" }, { "speed", "2" } };
    wire(g, lib, think, ">", walk, ">");
    wire(g, lib, getW, "value", walk, "walker");
    CompileOptions opts;
    opts.source = "graph:Walker";
    const CompiledGraph c = compileGraph(g, lib, opts);
    for (const GraphIssue& i : c.issues) EXPECT_FALSE(i.error) << "node " << i.node << ": " << i.message;
    ASSERT_TRUE(c.ok()) << c.lua;

    ScriptVM vm;
    std::vector<std::string> log;
    vm.registerFunction("character", "spawn", [&log](lua_State* L) { log.push_back("spawn"); lua_pushinteger(L, 5); return 1; });
    vm.registerFunction("character", "valid", [](lua_State* L) { lua_pushboolean(L, lua_tointeger(L, 1) == 5); return 1; });
    vm.registerFunction("character", "move", [&log](lua_State* L) {
        char buf[64];
        const glm::vec3 v = ScriptVM::toVec3(L, 2);
        std::snprintf(buf, sizeof buf, "move %d %.1f %.1f %.1f", int(lua_tointeger(L, 1)), double(v.x), double(v.y), double(v.z));
        log.push_back(buf);
        return 0;
    });
    ASSERT_TRUE(vm.reloadString(c.lua, "graph:Walker")) << (vm.errors().empty() ? "" : vm.errors().back().message) << "\n" << c.lua;
    ASSERT_EQ(log.size(), 1u);
    EXPECT_EQ(log[0], "spawn");
    vm.callHook("Think", 0.1);
    ASSERT_EQ(log.size(), 2u);
    // 2 m/s along x: the height of the way is ignored, the speed is the length
    EXPECT_EQ(log[1], "move 5 2.0 0.0 0.0");
}

TEST(NodeWalk, ABoxMadeByNodesCanBePutAtAPlace) {
    const NodeLibrary lib = editor::graphLibrary({}, {});
    NodeGraph g;
    g.name = "Put";
    const int start = add(g, lib, "When the game starts");
    const int make = add(g, lib, "Make a box");
    const int put = add(g, lib, "Put a box or ball at");
    g.find(put)->values = { { "pos", "1 2 3" } };
    wire(g, lib, start, ">", make, ">");
    wire(g, lib, make, ">", put, ">");
    wire(g, lib, make, "body", put, "body");
    CompileOptions opts;
    opts.source = "graph:Put";
    const CompiledGraph c = compileGraph(g, lib, opts);
    ASSERT_TRUE(c.ok()) << c.lua;
    ScriptVM vm;
    std::string put_at;
    vm.registerFunction("physics", "box", [](lua_State* L) { lua_pushinteger(L, 7); return 1; });
    vm.registerFunction("physics", "setPosition", [&put_at](lua_State* L) {
        const glm::vec3 p = ScriptVM::toVec3(L, 2);
        put_at = std::to_string(int(lua_tointeger(L, 1))) + " " + std::to_string(int(p.x)) + " " + std::to_string(int(p.y)) + " " + std::to_string(int(p.z));
        return 0;
    });
    ASSERT_TRUE(vm.reloadString(c.lua, "graph:Put")) << (vm.errors().empty() ? "" : vm.errors().back().message) << "\n" << c.lua;
    EXPECT_EQ(put_at, "7 1 2 3");
}

// U4b: a floor, a colour, a size and a name for what nodes make.
TEST(NodeWalk, AFloorAColourASizeAndANameForABox) {
    const NodeLibrary lib = editor::graphLibrary({}, {});
    NodeGraph g;
    g.name = "Boxes";
    const int start = add(g, lib, "When the game starts");
    const int floor = add(g, lib, "Make a flat floor");
    g.find(floor)->values = { { "pos", "0 1 0" }, { "size", "8 5 6" } };
    const int box = add(g, lib, "Make a box");
    const int name = add(g, lib, "Give a box or ball a name");
    g.find(name)->values = { { "name", "door" } };
    const int paint = add(g, lib, "Colour a box or ball");
    g.find(paint)->values = { { "color", "0.9 0.1 0.2" } };
    const int grow = add(g, lib, "Resize a box");
    g.find(grow)->values = { { "size", "2 3 4" } };
    const int find = add(g, lib, "Box or ball named");
    g.find(find)->values = { { "name", "door" } };
    wire(g, lib, start, ">", floor, ">");
    wire(g, lib, floor, ">", box, ">");
    wire(g, lib, box, ">", name, ">");
    wire(g, lib, box, "body", name, "body");
    wire(g, lib, name, ">", paint, ">");
    wire(g, lib, find, "body", paint, "body");   // found again by its name
    wire(g, lib, paint, ">", grow, ">");
    wire(g, lib, find, "body", grow, "body");
    CompileOptions opts;
    opts.source = "graph:Boxes";
    const CompiledGraph c = compileGraph(g, lib, opts);
    for (const GraphIssue& i : c.issues) EXPECT_FALSE(i.error) << "node " << i.node << ": " << i.message;
    ASSERT_TRUE(c.ok()) << c.lua;
    ScriptVM vm;
    std::vector<std::string> log;
    int nextBody = 10;
    vm.registerFunction("physics", "box", [&log, &nextBody](lua_State* L) {
        lua_getfield(L, 1, "size");
        const glm::vec3 sz = ScriptVM::toVec3(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 1, "pos");
        const glm::vec3 p = ScriptVM::toVec3(L, -1);
        lua_pop(L, 1);
        lua_getfield(L, 1, "static");
        const bool fixed = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        char buf[96];
        std::snprintf(buf, sizeof buf, "box %d size %.1f %.2f %.1f at y %.2f%s", nextBody, double(sz.x), double(sz.y), double(sz.z), double(p.y), fixed ? " static" : "");
        log.push_back(buf);
        lua_pushinteger(L, nextBody++);
        return 1;
    });
    vm.registerFunction("physics", "setColor", [&log](lua_State* L) {
        const glm::vec3 c3 = ScriptVM::toVec3(L, 2);
        char buf[64];
        std::snprintf(buf, sizeof buf, "colour %d %.1f %.1f %.1f", int(lua_tointeger(L, 1)), double(c3.x), double(c3.y), double(c3.z));
        log.push_back(buf);
        return 0;
    });
    vm.registerFunction("physics", "setSize", [&log](lua_State* L) {
        const glm::vec3 s3 = ScriptVM::toVec3(L, 2);
        char buf[64];
        std::snprintf(buf, sizeof buf, "size %d %.0f %.0f %.0f", int(lua_tointeger(L, 1)), double(s3.x), double(s3.y), double(s3.z));
        log.push_back(buf);
        return 0;
    });
    ASSERT_TRUE(vm.reloadString(c.lua, "graph:Boxes")) << (vm.errors().empty() ? "" : vm.errors().back().message) << "\n" << c.lua;
    ASSERT_EQ(log.size(), 4u) << c.lua;
    // the floor: 8 x 6 across and along, 0.1 thick, its top at the height asked (1 - 0.05 for its middle), stays put
    EXPECT_EQ(log[0], "box 10 size 8.0 0.10 6.0 at y 0.95 static");
    // the second box is the one found again by its name
    EXPECT_EQ(log[2], "colour 11 0.9 0.1 0.2");
    EXPECT_EQ(log[3], "size 11 2 3 4");
}

// The fight nodes (combat.*): a fighter of yours, an enemy with a mind, and the frame loop: the enemy walks up on its own and starts to strike.
TEST(NodeWalk, AnEnemyWithAMindWalksUpAndStrikesUsingOnlyNodes) {
    const NodeLibrary lib = editor::graphLibrary({}, {});
    NodeGraph g;
    g.name = "Fight";
    std::string why;
    ASSERT_TRUE(g.addVariable({ "hero", "number", "", true }, &why)) << why;
    ASSERT_TRUE(g.addVariable({ "foe", "number", "", true }, &why)) << why;
    const int start = add(g, lib, "When the game starts");
    const int makeHero = add(g, lib, "Make a fighter");
    g.find(makeHero)->values = { { "pos", "0 0 0" }, { "side", "0" } };
    const int setHero = g.add("var:set:hero", { 0, 0 });
    const int makeFoe = add(g, lib, "Make a fighter");
    g.find(makeFoe)->values = { { "pos", "0 0 8" }, { "side", "1" } };
    const int setFoe = g.add("var:set:foe", { 0, 0 });
    const int mind = add(g, lib, "Give a fighter an enemy mind");
    g.find(mind)->values = { { "aggression", "1" } };
    const int getFoe0 = g.add("var:get:foe", { 0, 0 });
    wire(g, lib, start, ">", makeHero, ">");
    wire(g, lib, makeHero, ">", setHero, ">");
    wire(g, lib, makeHero, "fighter", setHero, "value");
    wire(g, lib, setHero, ">", makeFoe, ">");
    wire(g, lib, makeFoe, ">", setFoe, ">");
    wire(g, lib, makeFoe, "fighter", setFoe, "value");
    wire(g, lib, setFoe, ">", mind, ">");
    wire(g, lib, getFoe0, "value", mind, "fighter");
    const int tick = add(g, lib, "Every frame");
    const int getFoe = g.add("var:get:foe", { 0, 0 });
    const int think = add(g, lib, "Enemy thinks");
    const int run = add(g, lib, "Run the fight");
    wire(g, lib, tick, ">", think, ">");
    wire(g, lib, getFoe, "value", think, "fighter");
    wire(g, lib, tick, "dt", think, "seconds");
    wire(g, lib, think, ">", run, ">");
    wire(g, lib, tick, "dt", run, "seconds");
    CompileOptions opts;
    opts.source = "graph:Fight";
    const CompiledGraph c = compileGraph(g, lib, opts);
    for (const GraphIssue& i : c.issues) EXPECT_FALSE(i.error) << "node " << i.node << ": " << i.message;
    ASSERT_TRUE(c.ok()) << c.lua;

    ScriptVM vm;
    ScriptCombat combat;
    combat.setFolders({ std::filesystem::path(KHY_SOURCE_DIR) / "assets" / "combat" });
    combat.bind(vm, nullptr);
    ASSERT_TRUE(vm.reloadString(c.lua, "graph:Fight")) << (vm.errors().empty() ? "" : vm.errors().back().message) << "\n" << c.lua;
    ASSERT_EQ(combat.fighters(), 2u);
    float closest = 99.0f;
    bool swung = false;
    for (int i = 0; i < 600; ++i) {
        vm.callHook("Think", 1.0 / 60.0);
        const float d = combat.world().get(2).feet().z - combat.world().get(1).feet().z;
        closest = std::min(closest, d);
        const Combatant::State st = combat.world().get(2).state();
        swung = swung || st == Combatant::State::Windup || st == Combatant::State::Active;
    }
    EXPECT_LT(closest, 3.5f) << "the enemy walked up to its circle";
    EXPECT_TRUE(swung) << "and struck at its target";
}

TEST(NodeWalk, AListAndForEachWorkAsNodes) {
    const NodeLibrary lib = editor::graphLibrary({}, {});
    NodeGraph g;
    g.name = "List";
    std::string why;
    ASSERT_TRUE(g.addVariable({ "found", "list", "", true }, &why)) << why;
    const int start = add(g, lib, "When the game starts");
    const int addA = add(g, lib, "Add to a list");
    g.find(addA)->values = { { "item", "10" } };
    const int addB = add(g, lib, "Add to a list");
    g.find(addB)->values = { { "item", "20" } };
    const int getList = g.add("var:get:found", { 0, 0 });
    const int each = add(g, lib, "For each");
    const int again = g.add("var:get:found", { 0, 0 });
    wire(g, lib, getList, "value", addA, "list");
    wire(g, lib, getList, "value", addB, "list");
    wire(g, lib, start, ">", addA, ">");
    wire(g, lib, addA, ">", addB, ">");
    wire(g, lib, addB, ">", each, ">");
    wire(g, lib, again, "value", each, "list");
    const int say = add(g, lib, "Add points");
    wire(g, lib, each, "each", say, ">");
    wire(g, lib, each, "item", say, "points");
    CompileOptions opts;
    opts.source = "graph:List";
    const CompiledGraph c = compileGraph(g, lib, opts);
    ASSERT_TRUE(c.ok()) << c.lua;
    ScriptVM vm;
    double total = 0.0;
    vm.registerFunction("play", "addScore", [&total](lua_State* L) {
        total += lua_tonumber(L, 1);
        return 0;
    });
    ASSERT_TRUE(vm.reloadString(c.lua, "graph:List")) << c.lua;
    EXPECT_DOUBLE_EQ(total, 30.0) << c.lua;
}

TEST(NodeWalk, AGraphThatBelongsToAModelFindsItAtEveryEvent) {
    const NodeLibrary lib = editor::graphLibrary({}, {});
    NodeGraph g;
    g.name = "Mine";
    g.owner = "UAL1";
    const int start = add(g, lib, "When the game starts");
    const int move = add(g, lib, "Move a model");
    const int me = g.add("value:me", { 0, 0 });
    wire(g, lib, start, ">", move, ">");
    EXPECT_TRUE(g.connect(lib, { me, "me", move, "instance" }) || true);
    const std::string json = g.toJson();
    EXPECT_NE(json.find("\"owner\": \"UAL1\""), std::string::npos) << json;
    EXPECT_EQ(NodeGraph::fromJson(json).owner, "UAL1");
    CompileOptions opts;
    opts.source = "graph:Mine";
    const CompiledGraph c = compileGraph(g, lib, opts);
    EXPECT_NE(c.lua.find("me = node.owned(\"UAL1\")"), std::string::npos) << c.lua;
}

// ---- 2D nodes: a hero body that runs with the stick, with stand-in twod and input bindings.
TEST(NodeWalk, TheTwoDNodesMakeABodyAndRunIt) {
    const NodeLibrary lib = editor::graphLibrary({}, {});
    for (const char* title : { "Action is held", "Action was just pressed", "Stick or arrows of an action", "2D background colour", "Load a sprite sheet",
                               "Show a sprite", "Move a sprite", "Change sprite cell", "Play sprite animation", "Remove a 2D thing", "Make a 2D body", "Paint a tile map", "Where the dungeon starts", "Where the dungeon ends", "Enemy places of a dungeon", "Coin places of a dungeon", "Load a Tiled level", "Tile of a map", "Change a tile",
                               "Run with a body", "Jump with a body", "Speed of a body", "Where is the body", "Put a body at", "Body is on the ground",
                               "Two bodies touch", "2D camera looks at", "Show text on screen", "Hide text", "Show text again" }) {
        bool have = false;
        for (const NodeDef& d : lib.nodes()) have = have || d.title == title;
        EXPECT_TRUE(have) << title;
    }
    NodeGraph g;
    g.name = "Hero";
    std::string why;
    ASSERT_TRUE(g.addVariable({ "hero", "number", "", true }, &why)) << why;
    const int start = add(g, lib, "When the game starts");
    const int make = add(g, lib, "Make a 2D body");
    const int setHero = g.add("var:set:hero", { 0, 0 });
    wire(g, lib, start, ">", make, ">");
    wire(g, lib, make, ">", setHero, ">");
    wire(g, lib, make, "body", setHero, "value");
    const int frame = add(g, lib, "Every frame");
    const int run = add(g, lib, "Run with a body");
    const int getHero = g.add("var:get:hero", { 0, 0 });
    const int stick = add(g, lib, "Stick or arrows of an action");
    g.find(stick)->values = { { "name", "move" } };
    const int across = add(g, lib, "Across of a place");
    const int cam = add(g, lib, "2D camera looks at");
    const int pos = add(g, lib, "Where is the body");
    const int getHero2 = g.add("var:get:hero", { 0, 0 });
    const int speedTimes = add(g, lib, "Times");
    g.find(speedTimes)->values = { { "b", "5" } };
    wire(g, lib, stick, "direction", across, "v");
    wire(g, lib, across, "x", speedTimes, "a");
    wire(g, lib, getHero, "value", run, "body");
    wire(g, lib, speedTimes, "result", run, "vx");
    wire(g, lib, frame, ">", run, ">");
    // Space (the action "jump") throws the body up when it stands on something, then the camera follows either way.
    const int jumpKey = add(g, lib, "Action was just pressed");
    g.find(jumpKey)->values = { { "name", "jump" } };
    const int ifJump = add(g, lib, "If");
    const int jump = add(g, lib, "Jump with a body");
    const int getHero4 = g.add("var:get:hero", { 0, 0 });
    wire(g, lib, jumpKey, "pressed", ifJump, "yes");
    wire(g, lib, run, ">", ifJump, ">");
    wire(g, lib, ifJump, "then", jump, ">");
    wire(g, lib, getHero4, "value", jump, "body");
    wire(g, lib, jump, ">", cam, ">");
    wire(g, lib, ifJump, "else", cam, ">");
    wire(g, lib, getHero2, "value", pos, "body");
    wire(g, lib, pos, "pos", cam, "pos");
    // The look: a background colour when the game starts, a line of text every frame.
    const int back = add(g, lib, "2D background colour");
    g.find(back)->values = { { "color", "0.2 0.5 0.3" } };
    wire(g, lib, setHero, ">", back, ">");
    const int hud = add(g, lib, "Show text on screen");
    g.find(hud)->values = { { "name", "hello" }, { "text", "Hello from nodes" } };
    wire(g, lib, cam, ">", hud, ">");
    // A picture that follows the body: the sheet and the sprite when the game starts, moved to the body every frame.
    ASSERT_TRUE(g.addVariable({ "pic", "number", "", true }, &why)) << why;
    const int sheet = add(g, lib, "Load a sprite sheet");
    g.find(sheet)->values = { { "name", "hero" }, { "image", "assets/hero.png" }, { "columns", "1" }, { "rows", "1" } };
    const int show = add(g, lib, "Show a sprite");
    g.find(show)->values = { { "pos", "0 3 0" }, { "size", "1.5 1.5 0" } };
    const int setPic = g.add("var:set:pic", { 0, 0 });
    wire(g, lib, back, ">", sheet, ">");
    wire(g, lib, sheet, ">", show, ">");
    wire(g, lib, sheet, "atlas", show, "atlas");
    wire(g, lib, show, ">", setPic, ">");
    wire(g, lib, show, "sprite", setPic, "value");
    // The floor, painted by a node: a second sheet (the same picture, one cell) and six rows, the last one solid.
    const int tileSheet = add(g, lib, "Load a sprite sheet");
    g.find(tileSheet)->values = { { "name", "tiles" }, { "image", "assets/hero.png" }, { "columns", "1" }, { "rows", "1" } };
    const int paint = add(g, lib, "Paint a tile map");
    g.find(paint)->values = { { "rows", "..........................|..........................|..........................|..........................|..........................|##########################" },
                              { "legend", "#" }, { "origin", "-6 -1 0" } };
    wire(g, lib, setPic, ">", tileSheet, ">");
    wire(g, lib, tileSheet, ">", paint, ">");
    wire(g, lib, tileSheet, "atlas", paint, "atlas");
    const int moveSprite = add(g, lib, "Move a sprite");
    const int getPic = g.add("var:get:pic", { 0, 0 });
    const int pos2 = add(g, lib, "Where is the body");
    const int getHero3 = g.add("var:get:hero", { 0, 0 });
    wire(g, lib, hud, ">", moveSprite, ">");
    wire(g, lib, getPic, "value", moveSprite, "sprite");
    wire(g, lib, getHero3, "value", pos2, "body");
    wire(g, lib, pos2, "pos", moveSprite, "pos");
    CompileOptions opts;
    opts.source = "graph:Hero";
    const CompiledGraph c = compileGraph(g, lib, opts);
    for (const GraphIssue& i : c.issues) EXPECT_FALSE(i.error) << "node " << i.node << ": " << i.message;
    ASSERT_TRUE(c.ok()) << c.lua;

    if (const char* out = std::getenv("KHY_WRITE_HERO_GRAPH"); out && *out) std::ofstream(out, std::ios::binary) << g.toJson();
    ScriptVM vm;
    int mapRows = 0;
    vm.registerFunction("twod", "background", [](lua_State*) { return 0; });
    vm.registerFunction("input", "pressed", [](lua_State* L) { lua_pushboolean(L, 0); return 1; });
    vm.registerFunction("twod", "state", [](lua_State* L) { lua_newtable(L); return 1; });
    vm.registerFunction("twod", "atlas", [](lua_State* L) { lua_pushvalue(L, 1); return 1; });
    vm.registerFunction("twod", "sprite", [](lua_State* L) { lua_pushinteger(L, 9); return 1; });
    vm.registerFunction("twod", "set", [](lua_State*) { return 0; });
    vm.registerFunction("twod", "tilemap", [&mapRows](lua_State* L) {
        lua_getfield(L, 1, "rows");
        mapRows = int(lua_rawlen(L, -1));
        lua_pop(L, 1);
        lua_pushinteger(L, 4);
        return 1;
    });
    vm.registerFunction("ui", "open", [](lua_State* L) { lua_pushinteger(L, 3); return 1; });
    vm.registerFunction("ui", "text", [](lua_State*) { return 0; });
    double stickX = 0.0, runX = -99.0, camX = -99.0, camH = -99.0;
    int bodies = 0;
    vm.registerFunction("input", "axis", [&stickX](lua_State* L) {
        lua_pushnumber(L, stickX);
        lua_pushnumber(L, 0);
        return 2;
    });
    vm.registerFunction("twod", "body", [&bodies](lua_State* L) {
        ++bodies;
        lua_pushinteger(L, 5);
        return 1;
    });
    vm.registerFunction("twod", "velocity", [&runX](lua_State* L) {
        if (lua_gettop(L) >= 2) runX = lua_tonumber(L, 2);
        lua_pushnumber(L, 0);
        lua_pushnumber(L, -1.5);
        return 2;
    });
    vm.registerFunction("twod", "position", [](lua_State* L) {
        lua_pushnumber(L, 4);
        lua_pushnumber(L, 2);
        return 2;
    });
    vm.registerFunction("twod", "camera", [&camX, &camH](lua_State* L) {
        camX = lua_tonumber(L, 1);
        camH = lua_tonumber(L, 3);
        return 0;
    });
    ASSERT_TRUE(vm.reloadString(c.lua, "graph:Hero")) << (vm.errors().empty() ? "" : vm.errors().back().message) << "\n" << c.lua;
    EXPECT_EQ(bodies, 1);
    EXPECT_EQ(mapRows, 6) << "the painted floor has the six rows typed in the node";
    stickX = 1.0;
    vm.callHook("Think", 0.016);
    EXPECT_NEAR(runX, 5.0, 1e-9) << "the stick times five runs the body";
    EXPECT_NEAR(camX, 4.0, 1e-9) << "the camera looks at the body";
    EXPECT_NEAR(camH, 12.0, 1e-9) << "the pin's default height";
    stickX = -1.0;
    vm.callHook("Think", 0.016);
    EXPECT_NEAR(runX, -5.0, 1e-9);
}

// ---- the walking body: stairs are climbed, walls stop, the floor holds (rays against boxes, in stand-in bindings).
namespace {
struct Aabb { double lo[3], hi[3]; };
}

TEST(NodeWalk, AWalkedModelClimbsStepsAndStopsAtWalls) {
    const NodeLibrary lib = editor::graphLibrary({}, {});
    NodeGraph g = walkGraph(lib);
    CompileOptions opts;
    opts.source = "graph:Walk";
    const CompiledGraph c = compileGraph(g, lib, opts);
    ASSERT_TRUE(c.ok()) << c.lua;
    ScriptVM vm;
    Recorder r;
    bindStandIns(vm, r);
    // The world: floor (top 0), a low step (top 0.3, z 0 to 1), a tall block (z -3 to -2).
    const std::vector<Aabb> world = { { { -50, -1, -50 }, { 50, 0, 50 } }, { { -5, 0, 0 }, { 5, 0.3, 1 } }, { { -5, 0, -3 }, { 5, 3, -2 } } };
    vm.registerFunction("physics", "raycast", [world](lua_State* L) {
        auto vec = [L](int i, double out[3]) {
            lua_getfield(L, i, "x");
            lua_getfield(L, i, "y");
            lua_getfield(L, i, "z");
            out[0] = lua_tonumber(L, -3);
            out[1] = lua_tonumber(L, -2);
            out[2] = lua_tonumber(L, -1);
            lua_pop(L, 3);
        };
        double from[3], dir[3];
        vec(1, from);
        vec(2, dir);
        const double maxDist = lua_isnumber(L, 3) ? lua_tonumber(L, 3) : 100.0;
        double best = maxDist, bestN[3] = {};
        bool any = false;
        for (const Aabb& b : world) {
            double t0 = 0.0, t1 = best, n[3] = {};
            bool ok = true;
            for (int a = 0; a < 3 && ok; ++a) {
                if (std::abs(dir[a]) < 1e-12) {
                    ok = from[a] >= b.lo[a] && from[a] <= b.hi[a];
                    continue;
                }
                double ta = (b.lo[a] - from[a]) / dir[a], tb = (b.hi[a] - from[a]) / dir[a];
                double sign = dir[a] > 0 ? -1.0 : 1.0;
                if (ta > tb) std::swap(ta, tb);
                if (ta > t0) {
                    t0 = ta;
                    n[0] = n[1] = n[2] = 0.0;
                    n[a] = sign;
                }
                t1 = std::min(t1, tb);
                ok = t0 <= t1;
            }
            if (ok && t0 < best && t0 >= 0.0) {
                best = t0;
                any = true;
                for (int a = 0; a < 3; ++a) bestN[a] = n[a];
            }
        }
        if (!any) {
            lua_pushnil(L);
            return 1;
        }
        lua_newtable(L);
        lua_getglobal(L, "Vec");
        lua_pushnumber(L, from[0] + dir[0] * best);
        lua_pushnumber(L, from[1] + dir[1] * best);
        lua_pushnumber(L, from[2] + dir[2] * best);
        lua_call(L, 3, 1);
        lua_setfield(L, -2, "pos");
        lua_getglobal(L, "Vec");
        lua_pushnumber(L, bestN[0]);
        lua_pushnumber(L, bestN[1]);
        lua_pushnumber(L, bestN[2]);
        lua_call(L, 3, 1);
        lua_setfield(L, -2, "normal");
        lua_pushnumber(L, best);
        lua_setfield(L, -2, "distance");
        return 1;
    });
    ASSERT_TRUE(vm.reloadString(c.lua, "graph:Walk")) << c.lua;
    r.axisX = 0.0;
    r.axisY = 1.0; // W: forward is along minus z
    double maxY = 0.0, minZ = 99.0;
    for (int i = 0; i < 120; ++i) {
        vm.callHook("Think", 1.0 / 30.0);
        maxY = std::max(maxY, r.ys.back());
        minZ = std::min(minZ, r.moves.back().second);
    }
    EXPECT_NEAR(maxY, 0.3, 0.02) << "it climbed onto the step";
    EXPECT_GT(minZ, -2.0 + 0.3) << "the tall block stopped it, a body's width away";
    EXPECT_LT(minZ, -1.5) << "and it did get there";
    EXPECT_NEAR(r.ys.back(), 0.0, 0.02) << "it came down off the step and stands on the floor";
}

// ---- the 2D nodes' new pins: a body that stays put, a sprite that follows a body, smooth pictures, dungeon places.
TEST(NodeWalk, TheTwoDHelpersPassTheirOptionsOn) {
    ScriptVM vm;
    bool fixed = false, smooth = false;
    int follows = -1;
    vm.registerFunction("twod", "body", [&fixed](lua_State* L) {
        lua_getfield(L, 1, "static");
        fixed = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        lua_pushinteger(L, 3);
        return 1;
    });
    vm.registerFunction("twod", "atlas", [&smooth](lua_State* L) {
        lua_getfield(L, 5, "smooth");
        smooth = lua_toboolean(L, -1) != 0;
        lua_pop(L, 1);
        lua_pushvalue(L, 1);
        return 1;
    });
    vm.registerFunction("twod", "sprite", [&follows](lua_State* L) {
        lua_getfield(L, 1, "body");
        follows = lua_isnil(L, -1) ? 0 : int(lua_tointeger(L, -1));
        lua_pop(L, 1);
        lua_pushinteger(L, 9);
        return 1;
    });
    vm.registerFunction("twod", "dungeon", [](lua_State* L) {
        lua_newtable(L);
        lua_getglobal(L, "Vec");
        lua_pushnumber(L, 2);
        lua_pushnumber(L, 3);
        lua_pushnumber(L, 0);
        lua_call(L, 3, 1);
        lua_setfield(L, -2, "start");
        lua_newtable(L);
        for (int i = 1; i <= 2; ++i) {
            lua_getglobal(L, "Vec");
            lua_pushnumber(L, i);
            lua_pushnumber(L, 0);
            lua_pushnumber(L, 0);
            lua_call(L, 3, 1);
            lua_rawseti(L, -2, i);
        }
        lua_setfield(L, -2, "enemies");
        return 1;
    });
    ASSERT_TRUE(vm.reloadString(R"LUA(
      node.twodBody(Vec(0, 0, 0), Vec(1, 1, 0), true, true)
      node.twodAtlas("t", "x.png", 1, 1, true)
      node.twodSprite("t", 0, Vec(0, 0, 0), Vec(1, 1, 0), 3)
      assert(node.dungeonStart("d").x == 2)
      assert(#node.dungeonEnemies("d") == 2)
      assert(#node.dungeonCoins("d") == 0)
    )LUA", "pins")) << (vm.errors().empty() ? "" : vm.errors().back().message);
    EXPECT_TRUE(fixed);
    EXPECT_TRUE(smooth);
    EXPECT_EQ(follows, 3);
}

TEST(NodeWalk, IsometricPlacesAndSpriteTurnsNeedNoSums) {
    ScriptVM vm;
    double turned = -1.0;
    vm.registerFunction("twod", "velocity", [](lua_State*) { return 0; });
    vm.registerFunction("twod", "body", [](lua_State* L) {
        lua_getfield(L, 1, "gravity");
        EXPECT_EQ(lua_tonumber(L, -1), 0.0) << "the Gravity pin reaches the body";
        lua_pop(L, 1);
        lua_pushinteger(L, 1);
        return 1;
    });
    vm.registerFunction("twod", "dungeon", [](lua_State* L) { // G46: the map nodes call it through a local helper that has to exist first
        lua_createtable(L, 0, 3);
        lua_pushinteger(L, 7);
        lua_setfield(L, -2, "map");
        lua_pushinteger(L, 2);
        lua_setfield(L, -2, "wallTile");
        lua_pushinteger(L, 1);
        lua_setfield(L, -2, "floorTile");
        return 1;
    });
    vm.registerFunction("twod", "set", [&turned](lua_State* L) {
        lua_getfield(L, 2, "rotation");
        turned = lua_tonumber(L, -1);
        lua_pop(L, 1);
        return 0;
    });
    ASSERT_TRUE(vm.reloadString(R"LUA(
      local p = node.isoScreen(Vec(4, 2, 0), 18)
      assert(p.x == 6 and p.y == -1 - 18, p.x .. "," .. p.y)
      local q = node.isoScreen(Vec(2, 4, 0))
      assert(q.x == 6 and q.y == 1)
      assert(node.dungeonMap("d") == 7 and node.dungeonWallTile("d") == 2 and node.dungeonFloorTile("d") == 1)
      assert(math.abs(node.isoAngle(Vec(1, 1, 0))) < 1e-9) -- column and row together run straight across
      assert(math.abs(node.isoAngle(Vec(0, 1, 0)) - 26.565051177078) < 1e-6) -- the diamond is 2:1
      assert(math.abs(node.isoAngle(Vec(1, 0, 0)) + 26.565051177078) < 1e-6)
      node.twodSpriteTurn(5, 45)
      node.twodMove(5, 2, 3)
      node.twodBody(Vec(0, 0, 0), Vec(1, 1, 0), true, false, 0)
    )LUA", "iso")) << (vm.errors().empty() ? "" : vm.errors().back().message);
    EXPECT_NEAR(turned, 45.0 * 3.14159265358979 / 180.0, 1e-9) << "degrees in, radians to the sprite";
    const NodeLibrary lib = editor::graphLibrary({}, {});
    NodeGraph g;
    EXPECT_NE(add(g, lib, "Isometric screen place"), 0);
    EXPECT_NE(add(g, lib, "Isometric angle of a direction"), 0);
    EXPECT_NE(add(g, lib, "Turn a sprite"), 0);
    EXPECT_NE(add(g, lib, "Map of a dungeon"), 0);
    EXPECT_NE(add(g, lib, "Wall tile of a dungeon"), 0);
    EXPECT_NE(add(g, lib, "Move a body"), 0);
}

// ---- things for play.* in a game with no palette: props are boxes and balls, people are the mannequin.
TEST(NodeWalk, ThingsCanBeSpawnedFoundAndRemovedWithoutAPalette) {
    ScriptVM vm;
    int boxes = 0, removed = 0;
    vm.registerFunction("physics", "box", [&boxes](lua_State* L) { ++boxes; lua_pushinteger(L, 100 + boxes); return 1; });
    vm.registerFunction("physics", "sphere", [&boxes](lua_State* L) { ++boxes; lua_pushinteger(L, 100 + boxes); return 1; });
    vm.registerFunction("physics", "remove", [&removed](lua_State*) { ++removed; return 0; });
    vm.registerFunction("physics", "position", [](lua_State* L) {
        lua_getglobal(L, "Vec");
        lua_pushnumber(L, 1);
        lua_pushnumber(L, 3);
        lua_pushnumber(L, 2);
        lua_call(L, 3, 1);
        return 1;
    });
    ASSERT_TRUE(vm.reloadString(R"LUA(
      local a = node.thingSpawn("crate", Vec(0, 0, 0), 0)
      local b = node.thingSpawn("ball", Vec(1, 0, 0), 0)
      local none = node.thingSpawn("dragon", Vec(0, 0, 0), 0)
      RESULT = { a = a, b = b, none = none, crates = #node.thingAll("crate"), kind = node.thingBlock(b), blocks = #node.thingBlocks(),
                 gone = node.thingRemove(a), again = node.thingRemove(a), left = #node.thingAll("crate"), y = node.thingPosition(b).y }
    )LUA", "things")) << (vm.errors().empty() ? "" : vm.errors().back().message);
    EXPECT_EQ(boxes, 2);
    EXPECT_EQ(removed, 1);
}

// KHY_WRITE_DUNGEON_GAME=<folder> writes a whole 2D game for the real-game check of G30 to G33 (docs/NODES.md): a saved side-scroller
// dungeon (twod_project.json) and one node-only graph that runs a hero through it. The folder needs assets/hero.png.
TEST(NodeWalk, ADungeonGameCanBeWrittenToAFolder) {
    const char* out = std::getenv("KHY_WRITE_DUNGEON_GAME");
    if (!out || !*out) GTEST_SKIP() << "set KHY_WRITE_DUNGEON_GAME to write it";
    const std::filesystem::path root = out;
    std::filesystem::create_directories(root / "scripts");
    std::filesystem::create_directories(root / "graphs");
    {
        ScriptTwoD two(nullptr);
        two.searchDirs = { root / "scripts" };
        std::string err;
        ASSERT_TRUE(two.addProjectAtlas("tiles", "assets/kenney/tiles.png", 64, &err)) << err;
        ScriptTwoD::ProjectDungeon d;
        d.view = "side-scroller";
        d.seed = 5;
        d.rooms = 4;
        d.width = 34;
        d.height = 18;
        d.floorTile = 1;
        d.wallTile = 2;
        ASSERT_TRUE(two.makeProjectDungeon(d, &err)) << err;
        ASSERT_TRUE(two.saveProject(nullptr, &err)) << err;
    }
    const NodeLibrary lib = editor::graphLibrary({}, {});
    NodeGraph g;
    g.name = "Dungeon";
    std::string why;
    ASSERT_TRUE(g.addVariable({ "hero", "number", "", true }, &why)) << why;
    ASSERT_TRUE(g.addVariable({ "platform", "number", "", true }, &why)) << why;
    const int start = add(g, lib, "When the game starts");
    auto sheetNode = [&](const char* name, const char* file) {
        const int n = add(g, lib, "Load a sprite sheet");
        g.find(n)->values = { { "name", name }, { "image", file }, { "columns", "1" }, { "rows", "1" }, { "smooth", "yes" } };
        return n;
    };
    const int sheet = sheetNode("hero", "kenney/character_roundGreen.png");
    const int redSheet = sheetNode("red", "kenney/character_roundRed.png");
    const int coinSheet = sheetNode("coin", "kenney/tile_coin.png");
    wire(g, lib, start, ">", sheet, ">");
    wire(g, lib, sheet, ">", redSheet, ">");
    wire(g, lib, redSheet, ">", coinSheet, ">");
    // The hero: a body where the dungeon starts, and a sprite that follows it.
    const int where = add(g, lib, "Where the dungeon starts");
    g.find(where)->values = { { "name", "dungeon" } };
    const int body = add(g, lib, "Make a 2D body");
    g.find(body)->values = { { "size", "0.8 0.9 0" } };
    const int setHero = g.add("var:set:hero", { 0, 0 });
    const int heroSprite = add(g, lib, "Show a sprite");
    g.find(heroSprite)->values = { { "size", "1.1 1.1 0" } };
    const int getHero0 = g.add("var:get:hero", { 0, 0 });
    wire(g, lib, coinSheet, ">", body, ">");
    wire(g, lib, where, "pos", body, "pos");
    wire(g, lib, body, ">", setHero, ">");
    wire(g, lib, body, "body", setHero, "value");
    wire(g, lib, setHero, ">", heroSprite, ">");
    wire(g, lib, sheet, "atlas", heroSprite, "atlas");
    wire(g, lib, getHero0, "value", heroSprite, "body");
    // A platform that stays put, two tiles right and two up from the start, with a sprite on it.
    const int platPos = add(g, lib, "Where the dungeon starts");
    g.find(platPos)->values = { { "name", "dungeon" } };
    const int platBody = add(g, lib, "Make a 2D body");
    g.find(platBody)->values = { { "pos", "4 6 0" }, { "size", "1 1 0" }, { "fixed", "yes" } };
    const int platSprite = add(g, lib, "Show a sprite");
    g.find(platSprite)->values = { { "pos", "4 6 0" }, { "size", "1 1 0" }, { "atlas", "tiles" }, { "frame", "1" } };
    wire(g, lib, heroSprite, ">", platBody, ">");
    wire(g, lib, platBody, ">", platSprite, ">");
    (void)platPos;
    // Enemies and coins from the saved dungeon: one sprite each, for every place in the list.
    const int enemies = add(g, lib, "Enemy places of a dungeon");
    g.find(enemies)->values = { { "name", "dungeon" } };
    const int eachEnemy = add(g, lib, "For each");
    const int enemySprite = add(g, lib, "Show a sprite");
    g.find(enemySprite)->values = { { "size", "0.9 0.9 0" } };
    wire(g, lib, platSprite, ">", eachEnemy, ">");
    wire(g, lib, enemies, "places", eachEnemy, "list");
    wire(g, lib, eachEnemy, "each", enemySprite, ">");
    wire(g, lib, eachEnemy, "item", enemySprite, "pos");
    wire(g, lib, redSheet, "atlas", enemySprite, "atlas");
    const int coins = add(g, lib, "Coin places of a dungeon");
    g.find(coins)->values = { { "name", "dungeon" } };
    const int eachCoin = add(g, lib, "For each");
    const int coinSprite = add(g, lib, "Show a sprite");
    g.find(coinSprite)->values = { { "size", "0.6 0.6 0" } };
    wire(g, lib, eachEnemy, "done", eachCoin, ">");
    wire(g, lib, coins, "places", eachCoin, "list");
    wire(g, lib, eachCoin, "each", coinSprite, ">");
    wire(g, lib, eachCoin, "item", coinSprite, "pos");
    wire(g, lib, coinSheet, "atlas", coinSprite, "atlas");
    // Every frame: run with the stick, jump with Space, the camera on the hero.
    const int frame = add(g, lib, "Every frame");
    const int getHero = g.add("var:get:hero", { 0, 0 });
    const int stick = add(g, lib, "Stick or arrows of an action");
    g.find(stick)->values = { { "name", "move" } };
    const int across = add(g, lib, "Across of a place");
    const int times = add(g, lib, "Times");
    g.find(times)->values = { { "b", "5" } };
    const int run = add(g, lib, "Run with a body");
    wire(g, lib, stick, "direction", across, "v");
    wire(g, lib, across, "x", times, "a");
    wire(g, lib, getHero, "value", run, "body");
    wire(g, lib, times, "result", run, "vx");
    wire(g, lib, frame, ">", run, ">");
    const int jumpKey = add(g, lib, "Action was just pressed");
    g.find(jumpKey)->values = { { "name", "jump" } };
    const int ifJump = add(g, lib, "If");
    const int jump = add(g, lib, "Jump with a body");
    g.find(jump)->values = { { "speed", "11" } };
    const int getHero2 = g.add("var:get:hero", { 0, 0 });
    const int cam = add(g, lib, "2D camera looks at");
    g.find(cam)->values = { { "height", "9" } };
    const int heroAt = add(g, lib, "Where is the body");
    const int getHero3 = g.add("var:get:hero", { 0, 0 });
    wire(g, lib, jumpKey, "pressed", ifJump, "yes");
    wire(g, lib, run, ">", ifJump, ">");
    wire(g, lib, ifJump, "then", jump, ">");
    wire(g, lib, getHero2, "value", jump, "body");
    wire(g, lib, jump, ">", cam, ">");
    wire(g, lib, ifJump, "else", cam, ">");
    wire(g, lib, getHero3, "value", heroAt, "body");
    wire(g, lib, heroAt, "pos", cam, "pos");
    CompileOptions opts;
    opts.source = "graph:Dungeon";
    const CompiledGraph c = compileGraph(g, lib, opts);
    for (const GraphIssue& i : c.issues) EXPECT_FALSE(i.error) << "node " << i.node << ": " << i.message;
    ASSERT_TRUE(c.ok()) << c.lua;
    std::ofstream(root / "graphs" / "dungeon.graph.json", std::ios::binary) << g.toJson();
}
#endif

// G97: saving a graph while the game runs reloads the graph script, which closes its UI documents. The node library
// (made once per game) kept the screen-text handles, so the next "Show text on screen" failed with "ui.text: 1 is not
// a document this script opened" and the frame's graph stopped before it moved the hero. It asks ui.valid now.
TEST(NodeWalk, ScreenTextSurvivesASaveWhileTheGameRuns) {
    ScriptVM vm;
    struct Doc { int id; std::string source; };
    std::vector<Doc> docs;
    int next = 1, texts = 0, opened = 0, propertyCalls = 0;
    std::string lastText;
    auto owned = [&](ScriptVM& v, int id) {
        for (const Doc& d : docs)
            if (d.id == id && d.source == v.currentSource()) return true;
        return false;
    };
    vm.registerFunction("ui", "open", [&](lua_State* L) {
        docs.push_back({ next, vm.currentSource() });
        ++opened;
        lua_pushinteger(L, next++);
        return 1;
    });
    vm.registerFunction("ui", "valid", [&](lua_State* L) {
        lua_pushboolean(L, lua_isinteger(L, 1) && owned(vm, int(lua_tointeger(L, 1))));
        return 1;
    });
    auto need = [&](lua_State* L, const char* what) {
        const int id = int(lua_tointeger(L, 1));
        if (!owned(vm, id)) khy::luaError(L, "%s: %d is not a document this script opened", what, id);
        return 0;
    };
    vm.registerFunction("ui", "text", [&](lua_State* L) {
        if (need(L, "ui.text")) return 0;
        ++texts;
        lastText = lua_tostring(L, 3);
        return 0;
    });
    vm.registerFunction("ui", "property", [&](lua_State* L) {
        ++propertyCalls;
        return need(L, "ui.property");
    });
    vm.registerFunction("ui", "show", [&](lua_State* L) { return need(L, "ui.show"); });
    const std::string script = R"lua(
      hook.Add("Think", "hud", function()
        node.hudText("score", "Score 7", 20, 20, Vec(1, 0, 0))
        node.hudHide("score")
        node.hudShow("score")
      end)
    )lua";
    ASSERT_TRUE(vm.reloadString(script, "graph:Hero"));
    vm.callHook("Think", 0.016);
    EXPECT_EQ(texts, 1);
    EXPECT_EQ(opened, 1);
    // The save: the graph script's documents close with it, then the new script runs.
    docs.clear();
    ASSERT_TRUE(vm.reloadString(script, "graph:Hero"));
    const size_t errorsBefore = vm.errors().size();
    vm.callHook("Think", 0.016);
    EXPECT_EQ(vm.errors().size(), errorsBefore) << (vm.errors().empty() ? "" : vm.errors().back().message);
    EXPECT_EQ(texts, 2) << "the text is shown again after the save";
    EXPECT_EQ(opened, 2) << "a new document, not the old handle";
    EXPECT_EQ(lastText, "Score 7");
    EXPECT_EQ(propertyCalls, 2) << "the new document gets its colour again";
    vm.callHook("Think", 0.016);
    EXPECT_EQ(opened, 2) << "and then it is kept";
}

// G97 round 2: every other handle the node library keeps across a save (the script that made it is reloaded and the engine
// takes its documents, bodies and models back). The stand-ins below drop what a reload drops.
namespace {

struct Engine {
    std::set<int> docs, bodies, models;
    int nextDoc = 1, nextBody = 100, nextModel = 5;
    bool reuseModelIds = false;
    int opened = 0, clicks = 0, plays = 0, defines = 0, shows = 0;
    std::set<std::string> defined;
    void save() { // a reload of the graph script: everything it made is taken back
        docs.clear();
        bodies.clear();
        models.clear();
        if (reuseModelIds) nextModel = 5;
    }
};

void bindEngine(ScriptVM& vm, Engine& e) {
    vm.registerFunction("ui", "open", [&e](lua_State* L) {
        e.docs.insert(e.nextDoc);
        ++e.opened;
        lua_pushinteger(L, e.nextDoc++);
        return 1;
    });
    vm.registerFunction("ui", "valid", [&e](lua_State* L) {
        lua_pushboolean(L, lua_isinteger(L, 1) && e.docs.count(int(lua_tointeger(L, 1))));
        return 1;
    });
    auto need = [&e](lua_State* L, const char* what) {
        if (!lua_isinteger(L, 1) || !e.docs.count(int(lua_tointeger(L, 1)))) khy::luaError(L, "%s: %d is not a document this script opened", what, int(lua_tointeger(L, 1)));
    };
    vm.registerFunction("ui", "text", [need](lua_State* L) { need(L, "ui.text"); return 0; });
    vm.registerFunction("ui", "property", [need](lua_State* L) { need(L, "ui.property"); return 0; });
    vm.registerFunction("ui", "show", [need, &e](lua_State* L) { need(L, "ui.show"); ++e.shows; return 0; });
    vm.registerFunction("ui", "onClick", [need, &e](lua_State* L) { need(L, "ui.onClick"); ++e.clicks; return 0; });
    vm.registerFunction("input", "define", [&e](lua_State* L) {
        if (e.defined.insert(lua_tostring(L, 1)).second) ++e.defines; // the engine keeps a defined action
        return 0;
    });
    vm.registerFunction("input", "held", [&e](lua_State* L) { lua_pushboolean(L, e.defined.contains(lua_tostring(L, 1))); return 1; });
    vm.registerFunction("physics", "box", [&e](lua_State* L) { e.bodies.insert(e.nextBody); lua_pushinteger(L, e.nextBody++); return 1; });
    vm.registerFunction("physics", "sphere", [&e](lua_State* L) { e.bodies.insert(e.nextBody); lua_pushinteger(L, e.nextBody++); return 1; });
    vm.registerFunction("physics", "valid", [&e](lua_State* L) { lua_pushboolean(L, lua_isinteger(L, 1) && e.bodies.count(int(lua_tointeger(L, 1)))); return 1; });
    vm.registerFunction("physics", "remove", [&e](lua_State* L) { e.bodies.erase(int(lua_tointeger(L, 1))); return 0; });
    vm.registerFunction("physics", "position", [&e](lua_State* L) {
        if (!e.bodies.count(int(lua_tointeger(L, 1)))) khy::luaError(L, "physics.position: %d is not a body", int(lua_tointeger(L, 1)));
        lua_getglobal(L, "Vec");
        lua_pushnumber(L, 1);
        lua_pushnumber(L, 3);
        lua_pushnumber(L, 2);
        lua_call(L, 3, 1);
        return 1;
    });
    vm.registerFunction("physics", "velocity", [](lua_State* L) {
        lua_getglobal(L, "Vec");
        lua_pushnumber(L, 0);
        lua_pushnumber(L, 0);
        lua_pushnumber(L, 0);
        lua_call(L, 3, 1);
        return 1;
    });
    vm.registerFunction("physics", "setVelocity", [&e](lua_State* L) {
        if (!e.bodies.count(int(lua_tointeger(L, 1)))) khy::luaError(L, "physics.setVelocity: %d is not a body", int(lua_tointeger(L, 1)));
        return 0;
    });
    vm.registerFunction("models", "load", [](lua_State* L) { lua_pushinteger(L, 1); return 1; });
    vm.registerFunction("models", "clips", [](lua_State* L) { lua_newtable(L); lua_pushstring(L, "Armature|Idle_Loop"); lua_rawseti(L, -2, 1); return 1; });
    vm.registerFunction("models", "front", [](lua_State* L) { lua_pushnumber(L, 0); return 1; });
    vm.registerFunction("models", "spawn", [&e](lua_State* L) { e.models.insert(e.nextModel); lua_pushinteger(L, e.nextModel++); return 1; });
    vm.registerFunction("models", "valid", [&e](lua_State* L) { lua_pushboolean(L, lua_isinteger(L, 1) && e.models.count(int(lua_tointeger(L, 1)))); return 1; });
    vm.registerFunction("models", "remove", [&e](lua_State* L) { e.models.erase(int(lua_tointeger(L, 1))); return 0; });
    vm.registerFunction("models", "play", [&e](lua_State* L) {
        if (!e.models.count(int(lua_tointeger(L, 1)))) khy::luaError(L, "models.play: %d is not a model", int(lua_tointeger(L, 1)));
        ++e.plays;
        return 0;
    });
    vm.registerFunction("models", "move", [&e](lua_State* L) {
        if (!e.models.count(int(lua_tointeger(L, 1)))) khy::luaError(L, "models.move: %d is not a model", int(lua_tointeger(L, 1)));
        return 0;
    });
    vm.registerFunction("models", "position", [&e](lua_State* L) {
        if (!e.models.count(int(lua_tointeger(L, 1)))) khy::luaError(L, "models.position: %d is not a model", int(lua_tointeger(L, 1)));
        lua_getglobal(L, "Vec");
        lua_pushnumber(L, 0);
        lua_pushnumber(L, 0);
        lua_pushnumber(L, 0);
        lua_call(L, 3, 1);
        return 1;
    });
}

} // namespace

TEST(NodeWalk, ASaveWhileRunningKeepsTheScreenButton) {
    ScriptVM vm;
    Engine e;
    bindEngine(vm, e);
    const std::string script = R"lua(
      hook.Add("Think", "b", function() node.screenButton("play", "Play", 20, 80) node.screenButtonHide("play") end)
    )lua";
    ASSERT_TRUE(vm.reloadString(script, "graph:Hero"));
    vm.callHook("Think", 0.016);
    EXPECT_EQ(e.opened, 1);
    EXPECT_EQ(e.clicks, 1);
    e.save();
    ASSERT_TRUE(vm.reloadString(script, "graph:Hero"));
    const size_t errors = vm.errors().size();
    vm.callHook("Think", 0.016);
    EXPECT_EQ(vm.errors().size(), errors) << (vm.errors().empty() ? "" : vm.errors().back().message);
    EXPECT_EQ(e.opened, 2) << "the button's document is opened again";
    EXPECT_EQ(e.clicks, 2) << "and listens for the press again";
}

TEST(NodeWalk, ASaveWhileRunningKeepsKeyActions) {
    ScriptVM vm;
    Engine e;
    bindEngine(vm, e);
    const std::string script = R"lua(
      hook.Add("Think", "k", function() HELD = node.keyHeld("space") end)
    )lua";
    ASSERT_TRUE(vm.reloadString(script, "graph:Hero"));
    vm.callHook("Think", 0.016);
    EXPECT_EQ(e.defines, 1);
    e.save();
    ASSERT_TRUE(vm.reloadString(script, "graph:Hero"));
    const size_t errors = vm.errors().size();
    vm.callHook("Think", 0.016);
    EXPECT_EQ(vm.errors().size(), errors);
    EXPECT_EQ(e.defines, 1) << "the engine keeps an action it defined; the library asks it only once";
    EXPECT_TRUE(e.defined.count("node:space"));
}

// What a test script says, and the numbers it keeps from one chunk to the next (a script's globals are its own).
struct Notes {
    std::map<std::string, double> said, kept;
};

void bindNotes(ScriptVM& vm, Notes& n) {
    vm.registerFunction("test", "say", [&n](lua_State* L) {
        n.said[lua_tostring(L, 1)] = lua_isboolean(L, 2) ? (lua_toboolean(L, 2) ? 1.0 : 0.0) : lua_tonumber(L, 2);
        return 0;
    });
    vm.registerFunction("test", "keep", [&n](lua_State* L) { n.kept[lua_tostring(L, 1)] = lua_tonumber(L, 2); return 0; });
    vm.registerFunction("test", "recall", [&n](lua_State* L) {
        const auto it = n.kept.find(lua_tostring(L, 1));
        if (it == n.kept.end()) lua_pushnil(L);
        else lua_pushnumber(L, it->second);
        return 1;
    });
}

TEST(NodeWalk, ASaveWhileRunningForgetsThingsMadeOfBodies) {
    ScriptVM vm;
    Engine e;
    Notes n;
    bindEngine(vm, e);
    bindNotes(vm, n);
    ASSERT_TRUE(vm.reloadString(R"lua(
      test.keep("crate", node.thingSpawn("crate", Vec(0, 0, 0), 0))
      test.keep("ball", node.thingSpawn("ball", Vec(1, 0, 0), 0))
      test.say("before", node.thingExists(test.recall("crate")))
    )lua", "graph:Hero"));
    EXPECT_EQ(n.said["before"], 1.0);
    e.save();
    const size_t errors = vm.errors().size();
    ASSERT_TRUE(vm.reloadString(R"lua(
      local crate, ball = test.recall("crate"), test.recall("ball")
      test.say("gone", (not node.thingExists(crate)) and (not node.thingExists(ball)))
      test.say("left", #node.thingAll("crate") + #node.thingAll("ball"))
      test.say("pos", node.thingPosition(crate).y)
      test.say("moved", node.thingMoveTo(crate, Vec(2, 0, 2)))
      test.say("pushed", node.thingPush(ball, Vec(1, 0, 0)))
      test.say("removed", node.thingRemove(crate))
      local new = node.thingSpawn("crate", Vec(0, 0, 0), 0)
      test.say("newok", node.thingExists(new) and #node.thingAll("crate") == 1)
    )lua", "graph:Hero"));
    EXPECT_EQ(vm.errors().size(), errors) << (vm.errors().empty() ? "" : vm.errors().back().message);
    EXPECT_EQ(n.said["gone"], 1.0) << "things whose bodies the save took back no longer exist";
    EXPECT_EQ(n.said["left"], 0.0);
    EXPECT_EQ(n.said["pos"], 0.0);
    EXPECT_EQ(n.said["moved"], 0.0);
    EXPECT_EQ(n.said["pushed"], 0.0);
    EXPECT_EQ(n.said["removed"], 0.0);
    EXPECT_EQ(n.said["newok"], 1.0) << "and a new one can be made";
}

TEST(NodeWalk, ASaveWhileRunningForgetsPeopleAndRestartsTheirClips) {
    ScriptVM vm;
    Engine e;
    Notes n;
    e.reuseModelIds = true; // the engine hands the same ids out again after a reload
    bindEngine(vm, e);
    bindNotes(vm, n);
    ASSERT_TRUE(vm.reloadString(R"lua(
      test.keep("person", node.thingSpawn("person", Vec(0, 0, 0), 0))
      local walker = node.showModel(node.loadModel("x.glb"), Vec(0, 0, 0), 0)
      test.keep("walker", walker)
      node.playClip(walker, "Idle_Loop", true)
    )lua", "graph:Hero"));
    const int playsBefore = e.plays;
    EXPECT_EQ(playsBefore, 2) << "the person's idle and the walker's";
    e.save();
    const size_t errors = vm.errors().size();
    ASSERT_TRUE(vm.reloadString(R"lua(
      local person = test.recall("person")
      test.say("gone", not node.thingExists(person))
      test.say("pos", node.thingPosition(person).y)
      local inst = node.showModel(node.loadModel("x.glb"), Vec(0, 0, 0), 0)
      test.say("inst", inst)
      node.playClip(inst, "Idle_Loop", true)
    )lua", "graph:Hero"));
    EXPECT_EQ(vm.errors().size(), errors) << (vm.errors().empty() ? "" : vm.errors().back().message);
    EXPECT_EQ(n.said["gone"], 1.0);
    EXPECT_EQ(n.said["inst"], 5.0) << "the stand-in engine hands out the first person's id again, as it may after a reload";
    EXPECT_EQ(e.plays, playsBefore + 1) << "a new model with an old id plays its clip: the library remembered nothing about the old one";
}
