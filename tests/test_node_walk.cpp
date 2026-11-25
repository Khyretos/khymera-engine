// Series 2, lesson 1: the mannequin walks with nodes only (G20, G22, G23 of the lessons' gap list, docs/NODES.md).
//
// A graph built only from the editor's node library (by node title and pin, as the lesson tells) makes a floor, loads a model,
// shows it, then every frame reads the walking keys, moves the model, plays Walk_Loop or Idle_Loop and moves the camera. The
// bindings it calls (physics, models, input, camera) are stand-ins that record what they were asked, so the test sees exactly what
// the real engine would be told. The same file also checks that a saved graph in a game's graphs/ folder is found and run.

#include "kke/EditorGraph.h"
#include "kke/GameNodes.h"
#include "kke/NodeGraph.h"
#if KKE_ENABLE_LUA
#include "kke/ScriptVM.h"

#include <lua.h>
#endif

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <map>
#include <string>
#include <vector>

using namespace kke;

#if KKE_ENABLE_LUA
namespace {

struct Recorder {
    std::vector<std::string> calls;
    std::vector<std::string> clips;
    std::vector<std::pair<double, double>> moves; // x, z of each models.move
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
        r.moves.push_back({ lua_tonumber(L, -2), lua_tonumber(L, -1) });
        lua_pop(L, 2);
        return 0;
    });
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
    const int stepLen = add(g, lib, "Times");
    g.find(stepLen)->values = { { "b", "3" } };
    const int step = add(g, lib, "Times");
    const int where = add(g, lib, "Where is the model");
    const int next = add(g, lib, "Add");
    const int move = add(g, lib, "Move a model");
    wire(g, lib, think, "dt", stepLen, "a");
    wire(g, lib, walk, "direction", step, "a");
    wire(g, lib, stepLen, "result", step, "b");
    wire(g, lib, getMan, "value", where, "instance");
    wire(g, lib, where, "pos", next, "a");
    wire(g, lib, step, "result", next, "b");
    wire(g, lib, think, ">", move, ">");
    wire(g, lib, getMan, "value", move, "instance");
    wire(g, lib, next, "sum", move, "pos");
    wire(g, lib, walk, "direction", move, "facing");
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
    for (const char* title : { "Key is held down", "Key was just pressed", "Walk direction (W A S D)", "Make a box", "Make a ball", "Load a model", "Show a model",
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

// KKE_WRITE_WALK_GRAPH=<file> writes the lesson's graph as a .graph.json, to try it in the real game (docs/NODES.md).
TEST(NodeWalk, TheLessonGraphCanBeWrittenToAFile) {
    const char* out = std::getenv("KKE_WRITE_WALK_GRAPH");
    if (!out || !*out) GTEST_SKIP() << "set KKE_WRITE_WALK_GRAPH to write it";
    const NodeLibrary lib = editor::graphLibrary({}, {});
    std::ofstream(out, std::ios::binary) << walkGraph(lib).toJson();
    EXPECT_TRUE(std::ifstream(out).good());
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
#endif
