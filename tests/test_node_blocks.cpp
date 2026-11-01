// More node-graph blocks and your own blocks (ENG-F51, kke/NodeGraph.h):
// sums, yes/no logic, words, remembering, "Only the first time", "One after
// another", play.push / moveTo / setScore, and "Make a block" from picked
// blocks, all run as the Lua they compile to.

#include "kke/NodeGraph.h"
#include "kke/PlayBlocks.h"
#include "kke/PlayScript.h"
#if KKE_ENABLE_LUA
#include "kke/ScriptVM.h"

#include "FakePlayWorld.h"
#endif

#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

using namespace kke;

namespace {

CompileOptions opts(std::string source, uint32_t owner = 0) {
    CompileOptions o;
    o.source = std::move(source);
    o.owner = owner;
    return o;
}

NodeLibrary playLibrary() { return NodeLibrary::fromApi(playApiFunctions(), playApiEvents()); }

int count(const NodeGraph& g, int inside) {
    return int(std::count_if(g.nodes.begin(), g.nodes.end(), [&](const GraphNode& n) { return n.inside == inside; }));
}

// When the game starts -> Add points (1) -> Say "hi" -> Add points (2), the
// middle two to be made into a block.
struct Chain {
    NodeGraph g;
    int start = 0, a = 0, say = 0, b = 0, score = 0;
    explicit Chain(const NodeLibrary& lib) {
        start = g.add("flow:start", { 0, 0 });
        a = g.add("call:play.addScore", { 300, 0 });
        say = g.add("call:play.say", { 600, 0 });
        b = g.add("call:play.addScore", { 900, 0 });
        score = g.add("call:play.score", { 300, 200 });
        g.find(b)->values["points"] = "2";
        EXPECT_TRUE(g.connect(lib, { start, ">", a, ">" }));
        EXPECT_TRUE(g.connect(lib, { a, ">", say, ">" }));
        EXPECT_TRUE(g.connect(lib, { say, ">", b, ">" }));
        EXPECT_TRUE(g.connect(lib, { score, "score", say, "text" })); // a value from outside, into the block
    }
};

} // namespace

TEST(NodeBlocks, TheNewBlocksAreInTheLibrary) {
    const NodeLibrary lib = playLibrary();
    for (const char* t : { "value:less", "value:subtract", "value:multiply", "value:divide", "value:and", "value:or", "value:not",
                           "value:join", "value:distance", "value:chance", "value:recall", "flow:remember", "flow:once", "flow:sequence",
                           "call:play.push", "call:play.moveTo", "call:play.setScore" })
        EXPECT_NE(lib.find(t), nullptr) << t;
}

TEST(NodeBlocks, MakeABlockFromPickedOnes) {
    const NodeLibrary lib = playLibrary();
    Chain c(lib);
    const NodeGraph::MadeBlock made = c.g.makeBlock(lib, { c.a, c.say }, "Cheer");
    ASSERT_TRUE(made.error.empty()) << made.error;
    ASSERT_NE(made.block, 0);
    const GraphBlock* b = c.g.block(made.block);
    ASSERT_NE(b, nullptr);
    EXPECT_EQ(b->title, "Cheer");
    ASSERT_EQ(b->inputs.size(), 1u) << "the score wired in from outside";
    EXPECT_EQ(b->inputs[0].type, api_type::Text) << "typed as the pin it went into";
    EXPECT_TRUE(b->outputs.empty());
    // Inside: the two picked, a Start and an End. Outside: the rest and its use.
    EXPECT_EQ(count(c.g, made.block), 4);
    EXPECT_EQ(c.g.find(c.a)->inside, made.block);
    EXPECT_EQ(c.g.find(c.score)->inside, 0);
    const GraphNode* use = c.g.find(made.use);
    ASSERT_NE(use, nullptr);
    EXPECT_EQ(use->inside, 0);
    const NodeDef* d = c.g.nodeDef(lib, *use);
    ASSERT_NE(d, nullptr);
    EXPECT_EQ(d->title, "Cheer");
    EXPECT_NE(d->input("in1"), nullptr);
    // Wired the way they were: start -> use -> b; score -> use.in1.
    EXPECT_NE(std::find(c.g.links.begin(), c.g.links.end(), GraphLink{ c.start, ">", made.use, ">" }), c.g.links.end());
    EXPECT_NE(std::find(c.g.links.begin(), c.g.links.end(), GraphLink{ made.use, ">", c.b, ">" }), c.g.links.end());
    EXPECT_NE(std::find(c.g.links.begin(), c.g.links.end(), GraphLink{ c.score, "score", made.use, "in1" }), c.g.links.end());
    for (const GraphLink& l : c.g.links) EXPECT_EQ(c.g.find(l.fromNode)->inside, c.g.find(l.toNode)->inside) << "no wire crosses a block's edge";
    // Nothing may be wired across the edge afterwards either.
    EXPECT_FALSE(c.g.connect(lib, { c.score, "score", c.say, "text" }));
    // In the list of blocks to add.
    ASSERT_EQ(c.g.blockDefs().size(), 1u);
    EXPECT_EQ(c.g.blockDefs()[0].type, "my:" + std::to_string(made.block));

    // It survives a save.
    const NodeGraph back = NodeGraph::fromJson(c.g.toJson(), "test");
    EXPECT_EQ(back.toJson(), c.g.toJson());
    ASSERT_NE(back.block(made.block), nullptr);
    EXPECT_EQ(back.find(c.say)->inside, made.block);
}

TEST(NodeBlocks, WhatCantBeABlock) {
    const NodeLibrary lib = playLibrary();
    Chain c(lib);
    EXPECT_FALSE(c.g.makeBlock(lib, {}, "x").error.empty());
    EXPECT_FALSE(c.g.makeBlock(lib, { c.start, c.a }, "x").error.empty()) << "a When starts a chain, a block doesn't";
    EXPECT_FALSE(c.g.makeBlock(lib, { c.score }, "x").error.empty()) << "values alone";
    // Two ways on: the If's yes and no lead to different blocks outside.
    NodeGraph g;
    const int s = g.add("flow:start", { 0, 0 });
    const int iff = g.add("flow:if", { 300, 0 });
    const int x = g.add("call:play.say", { 600, 0 });
    const int y = g.add("call:play.say", { 600, 200 });
    ASSERT_TRUE(g.connect(lib, { s, ">", iff, ">" }));
    ASSERT_TRUE(g.connect(lib, { iff, "then", x, ">" }));
    ASSERT_TRUE(g.connect(lib, { iff, "else", y, ">" }));
    EXPECT_FALSE(g.makeBlock(lib, { iff }, "x").error.empty());
    EXPECT_TRUE(g.blocks.empty()) << "a refused block changes nothing";
    EXPECT_EQ(g.links.size(), 3u);
}

TEST(NodeBlocks, BadSavedBlocksAreRefused) {
    EXPECT_THROW(NodeGraph::fromJson(R"({"nodes":[{"id":1,"type":"flow:start","in":7}],"links":[]})"), std::runtime_error);
    EXPECT_THROW(NodeGraph::fromJson(R"({"nodes":[{"id":1,"type":"flow:start"}],"links":[],"blocks":[{"id":1,"title":"x"}]})"),
                 std::runtime_error)
        << "a block id must not be a node id";
}

#if KKE_ENABLE_LUA

namespace {

struct GraphRun {
    ScriptVM vm;
    FakePlayWorld world;
    CompiledGraph compiled;
    bool ran = false;
    GraphRun() { bindPlayBlocks(vm, world); }
    NodeLibrary library() const { return NodeLibrary::fromApi(vm.apiFunctions(), vm.apiEvents()); }
    void load(const NodeGraph& g, const CompileOptions& o) {
        compiled = compileGraph(g, library(), o);
        ran = vm.reloadString(compiled.lua, o.source);
    }
    std::string why() const { return (vm.errors().empty() ? std::string() : vm.errors().back().message) + "\n" + compiled.lua; }
};

} // namespace

TEST(NodeBlocksLua, AMadeBlockRunsAsBefore) {
    GraphRun r;
    const NodeLibrary lib = r.library();
    Chain c(lib);
    r.load(c.g, opts("graph:before"));
    ASSERT_TRUE(r.ran) << r.why();
    const std::vector<std::string> saidBefore = r.world.said;
    const double pointsBefore = r.world.points;

    GraphRun r2;
    Chain c2(lib);
    // The score is picked too: a value wired in from outside is worked out
    // when the block starts (before its Add points), one inside where it's used.
    ASSERT_TRUE(c2.g.makeBlock(lib, { c2.a, c2.say, c2.score }, "Cheer").error.empty());
    r2.load(c2.g, opts("graph:after"));
    ASSERT_TRUE(r2.compiled.ok()) << r2.compiled.lua;
    ASSERT_TRUE(r2.ran) << r2.why();
    EXPECT_EQ(r2.world.said, saidBefore);
    EXPECT_EQ(r2.world.points, pointsBefore);
    EXPECT_EQ(r2.world.points, 3.0);
    EXPECT_EQ(r2.compiled.lua.find("remembered"), std::string::npos) << "a graph that remembers nothing has no helpers";
}

TEST(NodeBlocksLua, ABlockHandsBackWhatItWorkedOut) {
    // Inside: Remember "n" <- in1 * 2, End(out1 = Recalled "n"). Outside:
    // When the game starts -> use(in1 = 5) -> Say (its out1) -> use again (3) -> Say.
    GraphRun r;
    const NodeLibrary lib = r.library();
    NodeGraph g;
    const int start = g.add("flow:start", { 0, 0 });
    const int rem = g.add("flow:remember", { 300, 0 });
    const int times = g.add("value:multiply", { 300, 200 });
    const int five = g.add("value:add", { 0, 200 });
    const int say = g.add("call:play.say", { 600, 0 });
    const int recall = g.add("value:recall", { 300, 400 });
    g.find(five)->values["a"] = "5";
    g.find(rem)->values["name"] = "n";
    g.find(recall)->values["name"] = "n";
    ASSERT_TRUE(g.connect(lib, { start, ">", rem, ">" }));
    ASSERT_TRUE(g.connect(lib, { five, "sum", times, "a" }));
    ASSERT_TRUE(g.connect(lib, { times, "result", rem, "value" }));
    ASSERT_TRUE(g.connect(lib, { rem, ">", say, ">" }));
    ASSERT_TRUE(g.connect(lib, { recall, "value", say, "text" }));
    const NodeGraph::MadeBlock made = g.makeBlock(lib, { rem, times, recall }, "Double");
    ASSERT_TRUE(made.error.empty()) << made.error;
    const GraphBlock* b = g.block(made.block);
    ASSERT_EQ(b->inputs.size(), 1u);
    ASSERT_EQ(b->outputs.size(), 1u);
    r.load(g, opts("graph:double"));
    ASSERT_TRUE(r.compiled.ok()) << r.compiled.lua;
    ASSERT_TRUE(r.ran) << r.why();
    ASSERT_EQ(r.world.said.size(), 1u);
    EXPECT_EQ(r.world.said[0], "10");
    EXPECT_NE(r.compiled.lua.find("block" + std::to_string(made.block) + " = function(p, me)"), std::string::npos);
}

TEST(NodeBlocksLua, ABlockThatUsesItselfIsAnError) {
    GraphRun r;
    const NodeLibrary lib = r.library();
    Chain c(lib);
    const NodeGraph::MadeBlock made = c.g.makeBlock(lib, { c.a, c.say }, "Cheer");
    ASSERT_TRUE(made.error.empty());
    // Inside the block, a use of the block itself.
    const int self = c.g.add("my:" + std::to_string(made.block), { 400, 400 });
    c.g.find(self)->inside = made.block;
    ASSERT_TRUE(c.g.connect(lib, { c.say, ">", self, ">" }));
    const CompiledGraph compiled = compileGraph(c.g, lib, opts("graph:loop"));
    EXPECT_FALSE(compiled.ok());
    EXPECT_TRUE(std::any_of(compiled.issues.begin(), compiled.issues.end(), [&](const GraphIssue& i) { return i.node == self && i.error; }));
    // A When inside a block is an error too.
    const int when = c.g.add("flow:every", { 0, 600 });
    c.g.find(when)->inside = made.block;
    const CompiledGraph again = compileGraph(c.g, lib, opts("graph:loop"));
    EXPECT_TRUE(std::any_of(again.issues.begin(), again.issues.end(), [&](const GraphIssue& i) { return i.node == when && i.error; }));
}

TEST(NodeBlocksLua, SumsLogicAndWords) {
    GraphRun r;
    const NodeLibrary lib = r.library();
    NodeGraph g;
    const int start = g.add("flow:start", { 0, 0 });
    std::vector<int> says;
    int prev = start;
    // Each Say shows one value block's answer.
    auto show = [&](int value, const std::string& pin) {
        const int say = g.add("call:play.say", { 300.0f * float(says.size() + 1), 0 });
        EXPECT_TRUE(g.connect(lib, { prev, ">", say, ">" }));
        EXPECT_TRUE(g.connect(lib, { value, pin, say, "text" }));
        says.push_back(say);
        prev = say;
    };
    auto v = [&](const char* type, std::map<std::string, std::string> values) {
        const int n = g.add(type, { 0, 300 });
        g.find(n)->values = std::move(values);
        return n;
    };
    show(v("value:subtract", { { "a", "7" }, { "b", "2" } }), "result");
    show(v("value:multiply", { { "a", "3" }, { "b", "4" } }), "result");
    show(v("value:divide", { { "a", "9" }, { "b", "2" } }), "result");
    show(v("value:less", { { "a", "1" }, { "b", "2" } }), "yes");
    show(v("value:and", { { "a", "yes" }, { "b", "no" } }), "yes");
    show(v("value:or", { { "a", "yes" }, { "b", "no" } }), "yes");
    show(v("value:not", { { "a", "yes" } }), "yes");
    show(v("value:join", { { "a", "Score: " }, { "b", "3" } }), "text");
    show(v("value:distance", { { "a", "0 0 0" }, { "b", "3 4 0" } }), "metres");
    show(v("value:chance", { { "percent", "100" } }), "yes");
    show(v("value:chance", { { "percent", "0" } }), "yes");
    r.load(g, opts("graph:sums"));
    ASSERT_TRUE(r.compiled.ok()) << r.compiled.lua;
    ASSERT_TRUE(r.ran) << r.why();
    EXPECT_EQ(r.world.said, (std::vector<std::string>{ "5", "12", "4.5", "true", "false", "true", "false", "Score: 3", "5.0", "true", "false" }));
}

TEST(NodeBlocksLua, OnceSequenceAndMemoryAreForEachThing) {
    // On every tap: the first time say "hello", later add a point;
    // then 1, 2, 3 in order; and count the taps per thing.
    GraphRun r;
    const NodeLibrary lib = r.library();
    const uint32_t a = r.world.add("crate"), b = r.world.add("crate");
    NodeGraph g;
    const int tap = g.add("event:Clicked", { 0, 0 });
    const int seq = g.add("flow:sequence", { 300, 0 });
    const int once = g.add("flow:once", { 600, 0 });
    const int hello = g.add("call:play.say", { 900, 0 });
    const int point = g.add("call:play.addScore", { 900, 200 });
    const int rem = g.add("flow:remember", { 600, 400 });
    const int recall = g.add("value:recall", { 300, 600 });
    const int plus = g.add("value:add", { 450, 600 });
    const int sayCount = g.add("call:play.say", { 900, 400 });
    const int recall2 = g.add("value:recall", { 600, 600 });
    for (int n : { rem, recall, recall2 }) g.find(n)->values["name"] = "taps";
    g.find(hello)->values["text"] = "hello";
    g.find(plus)->values["b"] = "1";
    ASSERT_TRUE(g.connect(lib, { tap, ">", seq, ">" }));
    ASSERT_TRUE(g.connect(lib, { seq, "first", once, ">" }));
    ASSERT_TRUE(g.connect(lib, { once, "first", hello, ">" }));
    ASSERT_TRUE(g.connect(lib, { once, "later", point, ">" }));
    ASSERT_TRUE(g.connect(lib, { seq, "second", rem, ">" }));
    ASSERT_TRUE(g.connect(lib, { recall, "value", plus, "a" }));
    ASSERT_TRUE(g.connect(lib, { plus, "sum", rem, "value" }));
    ASSERT_TRUE(g.connect(lib, { seq, "third", sayCount, ">" }));
    ASSERT_TRUE(g.connect(lib, { recall2, "value", sayCount, "text" }));
    // A block's recipe: `me` is the thing tapped.
    CompileOptions o = opts("graph:recipe:crate");
    o.block = "crate";
    r.load(g, o);
    ASSERT_TRUE(r.compiled.ok()) << r.compiled.lua;
    ASSERT_TRUE(r.ran) << r.why();
    firePlayClicked(r.vm, a, glm::vec3(0.0f), "crate");
    firePlayClicked(r.vm, a, glm::vec3(0.0f), "crate");
    firePlayClicked(r.vm, b, glm::vec3(0.0f), "crate");
    firePlayClicked(r.vm, a, glm::vec3(0.0f), "crate");
    EXPECT_EQ(r.world.said, (std::vector<std::string>{ "hello", "1", "2", "hello", "1", "3" }));
    EXPECT_EQ(r.world.points, 2.0) << "a's second and third taps";
    EXPECT_TRUE(r.vm.errors().empty()) << r.why();
}

TEST(NodeBlocksLua, TheDoorOpensAndShutsWhenTapped) {
    GraphRun r;
    const uint32_t door = r.world.add("door"), other = r.world.add("door"), crate = r.world.add("crate");
    CompileOptions o = opts("graph:recipe:door");
    o.block = "door";
    r.load(playBlockRecipe("door"), o);
    ASSERT_TRUE(r.compiled.ok()) << r.compiled.lua;
    ASSERT_TRUE(r.ran) << r.why();
    auto tap = [&](uint32_t t) { firePlayClicked(r.vm, t, glm::vec3(0.0f), r.world.blockOf(t)); };
    tap(door);
    EXPECT_TRUE(r.world.isOpen(door));
    EXPECT_FALSE(r.world.isOpen(other)) << "only the one tapped";
    tap(door);
    EXPECT_FALSE(r.world.isOpen(door)) << "tapped again, it shuts";
    tap(other);
    tap(crate); // not a door: its recipe isn't this one
    EXPECT_TRUE(r.world.isOpen(other));
    EXPECT_TRUE(r.vm.errors().empty()) << r.why();
    // In Lua too, and a crate isn't a door.
    ASSERT_TRUE(r.vm.reloadString("play.say(tostring(play.open(3))) play.say(tostring(play.close(2))) play.say(tostring(play.isOpen(2)))",
                                  "test"))
        << r.why();
    EXPECT_EQ(r.world.said, (std::vector<std::string>{ "false", "true", "false" }));
}

TEST(NodeBlocksLua, PushMoveAndSetTheScore) {
    GraphRun r;
    const uint32_t crate = r.world.add("crate");
    ASSERT_TRUE(r.vm.reloadString("play.say(tostring(play.push(1, Vec(0, 50, 0))))\n"
                                  "play.say(tostring(play.moveTo(1, Vec(4, 0, 2))))\n"
                                  "play.say(tostring(play.push(99)))\n"
                                  "play.addScore(5) play.setScore(2) play.say(tostring(play.score()))\n",
                                  "test"))
        << r.why();
    EXPECT_EQ(r.world.said, (std::vector<std::string>{ "true", "true", "false", "2.0" }));
    ASSERT_EQ(r.world.pushes.size(), 1u);
    EXPECT_EQ(r.world.pushes[0].first, crate);
    EXPECT_EQ(r.world.pushes[0].second, glm::vec3(0, 20, 0)) << "capped at 20 m/s";
    EXPECT_EQ(r.world.things[crate].pos, glm::vec3(4, 0, 2));
}

#endif
