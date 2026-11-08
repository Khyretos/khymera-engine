// Blueprint parity for the node graph (kke/NodeGraph.h): named variables
// (Get / Set blocks, one value per thing or shared), your own block built
// from nothing with the inputs and outputs you choose, and watching the
// values that go along the wires ("graph.saw").

#include "kke/LuaAux.h"
#include "kke/NodeGraph.h"
#include "kke/PlayScript.h"
#if KKE_ENABLE_LUA
#include "kke/ScriptVM.h"

#include "FakePlayWorld.h"

#include <lua.h>
#endif

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

using namespace kke;

namespace {

NodeLibrary playLibrary() { return NodeLibrary::fromApi(playApiFunctions(), playApiEvents()); }

size_t lineCount(const std::string& s) { return size_t(std::count(s.begin(), s.end(), '\n')); }

} // namespace

TEST(NodeVariables, AddRenameChangeRemove) {
    const NodeLibrary lib = playLibrary();
    NodeGraph g;
    std::string why;
    ASSERT_TRUE(g.addVariable({ "hits", api_type::Number, "0", false }, &why)) << why;
    EXPECT_FALSE(g.addVariable({ "hits", api_type::Number, "", false }, &why)) << "taken";
    EXPECT_NE(why.find("already"), std::string::npos) << why;
    EXPECT_FALSE(g.addVariable({ "", api_type::Number, "", false }, &why));
    EXPECT_FALSE(g.addVariable({ "a.b", api_type::Number, "", false }, &why)) << "odd characters";
    EXPECT_FALSE(g.addVariable({ "speed", "colour", "", false }, &why)) << "not a type";
    EXPECT_FALSE(g.addVariable({ "speed", api_type::Number, "fast", false }, &why)) << "not a number";
    EXPECT_FALSE(g.addVariable({ "who", api_type::Thing, "3", false }, &why)) << "things are linked, not typed";
    ASSERT_TRUE(g.addVariable({ "best player", api_type::Text, "nobody", true }, &why)) << why;

    const std::vector<NodeDef> defs = g.variableDefs();
    ASSERT_EQ(defs.size(), 4u) << "a Get and a Set for each";
    EXPECT_EQ(defs[0].type, "var:get:hits");
    EXPECT_EQ(defs[1].type, "var:set:hits");
    EXPECT_EQ(defs[1].title, "Set hits");

    const int set = g.add("var:set:hits", { 300, 0 });
    const int get = g.add("var:get:hits", { 0, 200 });
    const int add = g.add("value:add", { 150, 200 });
    const int say = g.add("call:play.say", { 600, 0 });
    ASSERT_NE(g.nodeDef(lib, *g.find(set)), nullptr);
    EXPECT_EQ(g.nodeDef(lib, *g.find(get))->kind, NodeDef::Kind::Value);
    EXPECT_TRUE(g.connect(lib, { get, "value", add, "a" }));
    EXPECT_TRUE(g.connect(lib, { add, "sum", set, "value" }));
    EXPECT_TRUE(g.connect(lib, { get, "value", say, "text" }));
    EXPECT_FALSE(g.connect(lib, { say, ">", get, ">" })) << "a value block has no way in";

    ASSERT_TRUE(g.renameVariable("hits", "bumps", &why)) << why;
    EXPECT_EQ(g.find(set)->type, "var:set:bumps");
    EXPECT_EQ(g.find(get)->type, "var:get:bumps");
    EXPECT_FALSE(g.renameVariable("bumps", "best player", &why)) << "taken";
    EXPECT_FALSE(g.renameVariable("nothing", "x", &why));

    // Same type: wires stay. Another type: the ones made for the old type go.
    ASSERT_TRUE(g.changeVariable("bumps", { "ignored", api_type::Number, "5", true }, &why)) << why;
    EXPECT_EQ(g.variable("bumps")->start, "5");
    EXPECT_TRUE(g.variable("bumps")->shared);
    EXPECT_EQ(g.links.size(), 3u);
    ASSERT_TRUE(g.changeVariable("bumps", { "", api_type::Bool, "yes", false }, &why)) << why;
    EXPECT_TRUE(g.links.empty());
    EXPECT_FALSE(g.changeVariable("bumps", { "", api_type::Bool, "maybe", false }, &why));
    EXPECT_EQ(g.variable("bumps")->start, "yes") << "a bad change changes nothing";

    // JSON keeps them.
    const NodeGraph back = NodeGraph::fromJson(g.toJson());
    ASSERT_EQ(back.variables.size(), 2u);
    EXPECT_EQ(back.variables[1].name, "best player");
    EXPECT_EQ(back.variables[1].start, "nobody");
    EXPECT_TRUE(back.variables[1].shared);
    EXPECT_EQ(back.toJson(), g.toJson());
    EXPECT_THROW(NodeGraph::fromJson(R"({"variables":[{"name":"x","type":"number","start":"ten"}]})"), std::runtime_error);

    g.removeVariable("bumps");
    EXPECT_EQ(g.variable("bumps"), nullptr);
    EXPECT_EQ(g.find(set), nullptr) << "its blocks go with it";
    EXPECT_EQ(g.find(get), nullptr);
    EXPECT_NE(g.find(add), nullptr);

    // A graph without variables doesn't grow the key.
    EXPECT_EQ(NodeGraph{}.toJson().find("variables"), std::string::npos);
}

TEST(NodeVariables, ABlockFromNothing) {
    const NodeLibrary lib = playLibrary();
    NodeGraph g;
    const int b = g.newBlock("Double it");
    ASSERT_NE(g.block(b), nullptr);
    int start = 0, end = 0;
    for (const GraphNode& n : g.nodes) {
        if (n.inside == b && n.type == "my:start") start = n.id;
        if (n.inside == b && n.type == "my:end") end = n.id;
    }
    ASSERT_NE(start, 0);
    ASSERT_NE(end, 0);
    ASSERT_NE(g.linkInto(end, ">"), nullptr) << "starts as a block that does nothing and goes on";

    EXPECT_EQ(g.addBlockPin(b, true, api_type::Number, "Number"), "in1");
    EXPECT_EQ(g.addBlockPin(b, false, api_type::Number, "Twice"), "out1");
    EXPECT_EQ(g.addBlockPin(b, true, "colour", ""), "") << "not a type";
    EXPECT_EQ(g.addBlockPin(999, true, api_type::Number, ""), "") << "no such block";
    EXPECT_EQ(g.nodeDef(lib, *g.find(start))->outputs.size(), 2u) << "the way on and Number";
    EXPECT_EQ(g.nodeDef(lib, *g.find(end))->inputs.size(), 2u);

    const int times = g.add("value:multiply", { 300, 100 });
    g.find(times)->inside = b;
    ASSERT_TRUE(g.connect(lib, { start, "in1", times, "a" }));
    ASSERT_TRUE(g.connect(lib, { times, "result", end, "out1" }));

    const int use = g.add("my:" + std::to_string(b), { 300, 0 });
    const int go = g.add("flow:start", { 0, 0 });
    const int say = g.add("call:play.say", { 600, 0 });
    const int join = g.add("value:join", { 400, 200 });
    g.find(use)->values["in1"] = "4";
    g.find(join)->values["a"] = "Twice: ";
    ASSERT_TRUE(g.connect(lib, { go, ">", use, ">" }));
    ASSERT_TRUE(g.connect(lib, { use, ">", say, ">" }));
    ASSERT_TRUE(g.connect(lib, { use, "out1", join, "b" }));
    ASSERT_TRUE(g.connect(lib, { join, "text", say, "text" }));

    CompileOptions o;
    o.source = "graph:double";
    const CompiledGraph c = compileGraph(g, lib, o);
    ASSERT_TRUE(c.ok()) << c.lua;

#if KKE_ENABLE_LUA
    ScriptVM vm;
    FakePlayWorld world;
    bindPlayBlocks(vm, world);
    ASSERT_TRUE(vm.reloadString(c.lua, o.source)) << c.lua;
    ASSERT_EQ(world.said.size(), 1u) << c.lua;
    EXPECT_EQ(world.said[0], "Twice: 8");
#endif

    // Relabelling keeps the wires; a new type takes them off.
    EXPECT_TRUE(g.setBlockPin(b, true, "in1", api_type::Number, "How many"));
    EXPECT_EQ(g.block(b)->inputs[0].label, "How many");
    EXPECT_NE(g.linkInto(times, "a"), nullptr);
    EXPECT_FALSE(g.setBlockPin(b, true, "in1", "colour", ""));
    EXPECT_FALSE(g.setBlockPin(b, true, "in9", api_type::Text, ""));

    // Taking a pin off takes its wires off, inside and out.
    EXPECT_TRUE(g.removeBlockPin(b, false, "out1"));
    EXPECT_FALSE(g.removeBlockPin(b, false, "out1"));
    EXPECT_EQ(g.linkInto(end, "out1"), nullptr);
    EXPECT_EQ(g.linkInto(join, "b"), nullptr);
    EXPECT_TRUE(g.setBlockPin(b, true, "in1", api_type::Text, ""));
    EXPECT_EQ(g.linkInto(times, "a"), nullptr) << "made for a number";
    EXPECT_EQ(g.block(b)->inputs[0].label, "How many") << "an empty label keeps the old one";
    EXPECT_TRUE(g.removeBlockPin(b, true, "in1"));
    EXPECT_EQ(g.find(use)->values.count("in1"), 0u);
}

#if KKE_ENABLE_LUA

TEST(NodeVariablesLua, EachThingCountsOnItsOwnAndSharedCountsAll) {
    ScriptVM vm;
    FakePlayWorld world;
    bindPlayBlocks(vm, world);
    const NodeLibrary lib = NodeLibrary::fromApi(vm.apiFunctions(), vm.apiEvents());
    // A crate's recipe: when tapped -> hits = hits + 1 -> total = total + 1
    // -> say hits .. " of " .. total.
    NodeGraph g;
    ASSERT_TRUE(g.addVariable({ "hits", api_type::Number, "0", false }));
    ASSERT_TRUE(g.addVariable({ "total", api_type::Number, "10", true }));
    const int tapped = g.add("event:Clicked", { 0, 0 });
    const int setHits = g.add("var:set:hits", { 300, 0 });
    const int plus = g.add("value:add", { 150, 200 });
    g.find(plus)->values["b"] = "1";
    const int getHits = g.add("var:get:hits", { 0, 200 });
    const int setTotal = g.add("var:set:total", { 600, 0 });
    const int plus2 = g.add("value:add", { 450, 200 });
    g.find(plus2)->values["b"] = "1";
    const int getTotal = g.add("var:get:total", { 300, 300 });
    const int say = g.add("call:play.say", { 900, 0 });
    const int join = g.add("value:join", { 700, 200 });
    const int join2 = g.add("value:join", { 700, 300 });
    g.find(join2)->values["b"] = " of ";
    for (const GraphLink& l : std::vector<GraphLink>{ { tapped, ">", setHits, ">" },
                                                      { getHits, "value", plus, "a" },
                                                      { plus, "sum", setHits, "value" },
                                                      { setHits, ">", setTotal, ">" },
                                                      { getTotal, "value", plus2, "a" },
                                                      { plus2, "sum", setTotal, "value" },
                                                      { setTotal, ">", say, ">" },
                                                      { getHits, "value", join2, "a" },
                                                      { join2, "text", join, "a" },
                                                      { getTotal, "value", join, "b" },
                                                      { join, "text", say, "text" } })
        ASSERT_TRUE(g.connect(lib, l)) << l.fromNode << " " << l.fromPin << " -> " << l.toNode << " " << l.toPin;
    CompileOptions o;
    o.source = "graph:recipe:crate";
    o.block = "crate";
    const CompiledGraph c = compileGraph(g, lib, o);
    ASSERT_TRUE(c.ok()) << c.lua;
    ASSERT_TRUE(vm.reloadString(c.lua, o.source)) << (vm.errors().empty() ? "" : vm.errors().back().message) << "\n" << c.lua;
    const uint32_t a = world.add("crate"), b = world.add("crate");
    firePlayClicked(vm, a, glm::vec3(0.0f), "crate");
    firePlayClicked(vm, a, glm::vec3(0.0f), "crate");
    firePlayClicked(vm, b, glm::vec3(0.0f), "crate");
    EXPECT_EQ(world.said, (std::vector<std::string>{ "1 of 11", "2 of 12", "1 of 13" })) << c.lua;
}

TEST(NodeVariablesLua, WatchingShowsWhatWentAlongTheWires) {
    ScriptVM vm;
    FakePlayWorld world;
    bindPlayBlocks(vm, world);
    const NodeLibrary lib = NodeLibrary::fromApi(vm.apiFunctions(), vm.apiEvents());
    NodeGraph g;
    const int start = g.add("flow:start", { 0, 0 });
    const int roll = g.add("value:random", { 0, 200 });
    g.find(roll)->values = { { "low", "7" }, { "high", "7" } };
    const int add = g.add("call:play.addScore", { 300, 0 });
    ASSERT_TRUE(g.connect(lib, { start, ">", add, ">" }));
    ASSERT_TRUE(g.connect(lib, { roll, "value", add, "points" }));

    CompileOptions plain;
    plain.source = "graph:level";
    CompileOptions watched = plain;
    watched.trace = "graph.ran";
    watched.watch = "graph.saw";
    const CompiledGraph p = compileGraph(g, lib, plain);
    const CompiledGraph w = compileGraph(g, lib, watched);
    ASSERT_TRUE(p.ok()) << p.lua;
    ASSERT_TRUE(w.ok()) << w.lua;
    EXPECT_EQ(p.lua.find("graph.saw"), std::string::npos);
    EXPECT_NE(w.lua.find("graph.saw(" + std::to_string(add) + ", \"points\", "), std::string::npos) << w.lua;
    EXPECT_EQ(lineCount(p.lua), lineCount(w.lua)) << "same lines, so errors map the same";

    // What the sandbox registers: remember the last value on each wire.
    std::map<std::string, std::string> seen;
    vm.registerFunction("graph", "ran", [](lua_State*) { return 0; });
    vm.registerFunction("graph", "saw", [&seen](lua_State* L) {
        lua_settop(L, 3);
        seen[std::to_string(lua_tointeger(L, 1)) + ":" + lua_tostring(L, 2)] = luaL_tolstring(L, 3, nullptr);
        lua_pop(L, 1);
        return 1; // the value, unchanged
    });
    ASSERT_TRUE(vm.reloadString(w.lua, watched.source)) << (vm.errors().empty() ? "" : vm.errors().back().message) << "\n" << w.lua;
    EXPECT_EQ(world.points, 7.0) << "the value went through unchanged";
    EXPECT_EQ(seen[std::to_string(add) + ":points"], "7");
}

#endif
