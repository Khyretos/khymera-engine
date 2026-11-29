// Dependency graphs: can the game be finished, and what shape is it (khy/DepGraph.h, task 211).
#include "khy/DepGraph.h"
#include "khy/ScriptGen.h"
#include "khy/ScriptVM.h"

#include <gtest/gtest.h>
#include <lua.h>
#include <nlohmann/json.hpp>

#include <chrono>
#include <filesystem>
#include <string>

using namespace khy::dep;

namespace {

nlohmann::json parse(const char* text) { return nlohmann::json::parse(text); }

Graph graphOf(const char* text) {
    Graph g;
    std::string error;
    EXPECT_TRUE(fromJson(parse(text), g, &error)) << error;
    return g;
}

const Problem* problem(const Report& r, const std::string& code) {
    for (const Problem& p : r.problems)
        if (p.code == code) return &p;
    return nullptr;
}

std::filesystem::path sample(const char* name) { return std::filesystem::path(KHY_SOURCE_DIR) / "tools/dep/samples" / name; }

} // namespace

TEST(DepGraph, KindsReadInManySpellings) {
    NodeKind n{};
    EXPECT_TRUE(parseNodeKind("Items", n));
    EXPECT_EQ(n, NodeKind::Item);
    EXPECT_TRUE(parseNodeKind("pressure_plate", n));
    EXPECT_EQ(n, NodeKind::Button);
    EXPECT_TRUE(parseNodeKind("enemy", n));
    EXPECT_EQ(n, NodeKind::Slay);
    EXPECT_FALSE(parseNodeKind("banana", n));
    EdgeKind e{};
    EXPECT_TRUE(parseEdgeKind("leads_to", e));
    EXPECT_EQ(e, EdgeKind::LeadsTo);
    EXPECT_TRUE(parseEdgeKind("usesUp", e));
    EXPECT_EQ(e, EdgeKind::Uses);
}

TEST(DepGraph, BadFilesSayWhatIsWrong) {
    Graph g;
    std::string error;
    EXPECT_FALSE(fromJson(parse(R"({"nodes":[{"id":"a","kind":"wizard"}]})"), g, &error));
    EXPECT_NE(error.find("wizard"), std::string::npos);
    EXPECT_FALSE(fromJson(parse(R"({"nodes":[{"id":"a"},{"id":"a"}]})"), g, &error));
    EXPECT_NE(error.find("two nodes"), std::string::npos);
    EXPECT_FALSE(fromJson(parse(R"({"nodes":[{"id":"a"}],"edges":[{"from":"a","to":"b"}]})"), g, &error));
    EXPECT_NE(error.find("'b'"), std::string::npos);
    EXPECT_FALSE(fromJson(parse(R"({"nodes":[{"id":"a","needs":["a"]}]})"), g, &error));
}

TEST(DepGraph, JsonRoundTrips) {
    Graph g;
    std::string error;
    ASSERT_TRUE(loadFile(sample("dungeon-good.json"), g, &error)) << error;
    Graph back;
    ASSERT_TRUE(fromJson(toJson(g), back, &error)) << error;
    EXPECT_EQ(toJson(back), toJson(g));
    EXPECT_EQ(back.size(), g.size());
    EXPECT_EQ(back.edges().size(), g.edges().size());
}

TEST(DepGraph, GoodSamplePasses) {
    Graph g;
    std::string error;
    ASSERT_TRUE(loadFile(sample("dungeon-good.json"), g, &error)) << error;
    const Report r = check(g);
    EXPECT_TRUE(r.ok) << r.text(g);
    EXPECT_EQ(r.errors(), 0);
    EXPECT_EQ(r.warnings(), 0) << r.text(g);
    ASSERT_FALSE(r.critical.empty());
    EXPECT_EQ(g.node(r.critical.front()).id, "gate");
    EXPECT_EQ(g.node(r.critical.back()).id, "lich");
    EXPECT_GT(r.criticalMinutes, 10.0f);
    // The dark crypt is where both wings meet: a choke point, so act 1 ends there.
    ASSERT_EQ(r.acts.size(), 2u) << r.text(g);
    EXPECT_EQ(g.node(r.acts[0].closes).id, "crypt");
    EXPECT_EQ(r.acts[0].shape, "diamond");
    EXPECT_GE(r.acts[0].diamond, 0.75f);
    // The co-op levers are a bonus: a note, never an error.
    EXPECT_NE(problem(r, "needs-players"), nullptr);
}

TEST(DepGraph, BrokenSampleNamesItsSoftLock) {
    Graph g;
    std::string error;
    ASSERT_TRUE(loadFile(sample("dungeon-broken.json"), g, &error)) << error;
    const Report r = check(g);
    EXPECT_FALSE(r.ok);
    const Problem* p = problem(r, "used-up-twice");
    ASSERT_NE(p, nullptr) << r.text(g);
    EXPECT_EQ(p->severity, Severity::Error);
    EXPECT_NE(p->message.find("Soft lock"), std::string::npos);
    EXPECT_NE(p->message.find("'Small key'"), std::string::npos);
    EXPECT_NE(p->message.find("every order gets stuck"), std::string::npos);
    EXPECT_NE(p->fix.find("\"count\": 2"), std::string::npos);
}

TEST(DepGraph, CycleIsNamed) {
    const Graph g = graphOf(R"({"nodes":[{"id":"s","kind":"start"},{"id":"a","needs":["s","b"]},{"id":"b","needs":["a"]},
                                         {"id":"end","kind":"goal","needs":["b"]}]})");
    const Report r = check(g);
    EXPECT_FALSE(r.ok);
    const Problem* c = problem(r, "cycle");
    ASSERT_NE(c, nullptr) << r.text(g);
    EXPECT_NE(c->message.find("'a' needs 'b'"), std::string::npos) << c->message;
    const Problem* u = problem(r, "goal-unreached");
    ASSERT_NE(u, nullptr);
    EXPECT_NE(u->message.find("a loop"), std::string::npos) << u->message;
}

TEST(DepGraph, WalkingLoopsAreFine) {
    const Graph g = graphOf(R"({"nodes":[{"id":"s","kind":"start"},{"id":"a","kind":"area"},{"id":"b","kind":"area"},{"id":"end","kind":"goal"}],
        "edges":[{"from":"s","to":"a","kind":"leads-to"},{"from":"a","to":"b","kind":"leads-to"},{"from":"b","to":"a","kind":"leads-to"},
                 {"from":"b","to":"end","kind":"needs"}]})");
    const Report r = check(g);
    EXPECT_TRUE(r.ok) << r.text(g);
}

TEST(DepGraph, KeyBehindItsOwnLock) {
    const Graph g = graphOf(R"({"nodes":[{"id":"s","kind":"start"},{"id":"door","kind":"lock","label":"Red door"},
        {"id":"room","kind":"area"},{"id":"key","kind":"key","label":"Red key"},{"id":"end","kind":"goal"}],
        "edges":[{"from":"s","to":"door","kind":"needs"},{"from":"key","to":"door","kind":"unlocks"},
                 {"from":"door","to":"room","kind":"leads-to"},{"from":"room","to":"key","kind":"needs"},{"from":"door","to":"end","kind":"needs"}]})");
    const Report r = check(g);
    EXPECT_FALSE(r.ok);
    const Problem* p = problem(r, "key-behind-lock");
    ASSERT_NE(p, nullptr) << r.text(g);
    EXPECT_NE(p->message.find("'Red key' is behind its own lock 'Red door'"), std::string::npos) << p->message;
    EXPECT_EQ(problem(r, "cycle"), nullptr) << "the cycle is the same mistake, said once";
}

TEST(DepGraph, OrNodeNeedsOnlyOne) {
    const Graph g = graphOf(R"({"nodes":[{"id":"s","kind":"start"},{"id":"bomb","kind":"item","needs":["s"]},
        {"id":"never","kind":"task","needs":["missing_part"]},{"id":"missing_part","kind":"item","needs":["never"]},
        {"id":"wall","kind":"or","needs":["bomb","never"]},{"id":"end","kind":"goal","needs":["wall"]}]})");
    const Report r = check(g);
    EXPECT_TRUE(r.reached[static_cast<size_t>(g.find("end"))]);
    EXPECT_FALSE(r.reached[static_cast<size_t>(g.find("never"))]);
}

TEST(DepGraph, ItemNeededAfterItIsUsedUp) {
    // The rope is used up at the well, but the cliff needs it too; nothing makes the cliff come first.
    const Graph g = graphOf(R"({"nodes":[{"id":"s","kind":"start"},{"id":"rope","kind":"item","label":"Rope","needs":["s"]},
        {"id":"well","kind":"task","label":"Well","uses":["rope"]},{"id":"cliff","kind":"task","label":"Cliff","needs":["rope"]},
        {"id":"end","kind":"goal","needs":["well","cliff"]}]})");
    Report r = check(g);
    const Problem* p = problem(r, "needed-after-use");
    ASSERT_NE(p, nullptr) << r.text(g);
    EXPECT_NE(p->message.find("'Well'"), std::string::npos);
    EXPECT_NE(p->message.find("'Cliff'"), std::string::npos);
    // Fixed by order: the well needs the cliff done first.
    Graph fixed = g;
    ASSERT_TRUE(fixed.addEdge("cliff", "well", EdgeKind::Needs));
    r = check(fixed);
    EXPECT_TRUE(r.ok) << r.text(fixed);
    // Or by a refill.
    Graph refill = g;
    refill.node(refill.find("rope")).refill = true;
    EXPECT_TRUE(check(refill).ok);
}

TEST(DepGraph, CoopIsNeverRequired) {
    const char* text = R"({"players":2,"nodes":[{"id":"s","kind":"start"},
        {"id":"plate","kind":"button","label":"Heavy plate","minPlayers":2,"needs":["s"]},
        {"id":"end","kind":"goal","needs":["plate"]}]})";
    Graph g = graphOf(text);
    Report r = check(g);
    const Problem* p = problem(r, "coop-required");
    ASSERT_NE(p, nullptr) << r.text(g);
    EXPECT_NE(p->message.find("'Heavy plate'"), std::string::npos);
    // A way for one player (a block on the plate) fixes it.
    g.node(g.find("plate")).any = true;
    Node block;
    block.id = "block";
    block.label = "Push a block on";
    ASSERT_GE(g.addNode(block), 0);
    ASSERT_TRUE(g.addEdge("s", "block", EdgeKind::Needs));
    Node alt;
    alt.id = "alt";
    alt.kind = NodeKind::Or;
    ASSERT_GE(g.addNode(alt), 0);
    ASSERT_TRUE(g.addEdge("plate", "alt", EdgeKind::Needs));
    ASSERT_TRUE(g.addEdge("block", "alt", EdgeKind::Needs));
    g.goalId = "end";
    // end needs plate; move it to the or-gate.
    Graph h;
    for (const Node& n : g.nodes()) h.addNode(n);
    h.goalId = "end";
    h.players = 2;
    h.addEdge("s", "plate", EdgeKind::Needs);
    h.addEdge("s", "block", EdgeKind::Needs);
    h.addEdge("plate", "alt", EdgeKind::Needs);
    h.addEdge("block", "alt", EdgeKind::Needs);
    h.addEdge("alt", "end", EdgeKind::Needs);
    r = check(h);
    EXPECT_TRUE(r.ok) << r.text(h);
}

TEST(DepGraph, LayersAndCriticalPath) {
    // s -> a (2 min), s -> b (5 min), both -> end: the critical path goes through b.
    const Graph g = graphOf(R"({"nodes":[{"id":"s","kind":"start"},{"id":"a","minutes":2,"needs":["s"]},
        {"id":"b","minutes":5,"needs":["s"]},{"id":"end","kind":"goal","minutes":1,"needs":["a","b"]}]})");
    const Report r = check(g);
    ASSERT_TRUE(r.ok) << r.text(g);
    EXPECT_EQ(r.layer[static_cast<size_t>(g.find("end"))], 2);
    ASSERT_EQ(r.widths.size(), 3u);
    EXPECT_EQ(r.widths[1], 2);
    ASSERT_EQ(r.critical.size(), 3u);
    EXPECT_EQ(g.node(r.critical[1]).id, "b");
    EXPECT_FLOAT_EQ(r.criticalMinutes, 6.0f);
}

TEST(DepGraph, DominatorsCutActs) {
    // s -> {a, b} -> mid -> {c, d} -> end: mid is a choke point.
    const Graph g = graphOf(R"({"nodes":[{"id":"s","kind":"start"},{"id":"a","needs":["s"]},{"id":"b","needs":["s"]},
        {"id":"mid","needs":["a","b"]},{"id":"c","needs":["mid"]},{"id":"d","needs":["mid"]},{"id":"end","kind":"goal","needs":["c","d"]}]})");
    const Report r = check(g);
    ASSERT_TRUE(r.ok) << r.text(g);
    ASSERT_EQ(r.chokes.size(), 3u);
    EXPECT_EQ(g.node(r.chokes[1]).id, "mid");
    ASSERT_EQ(r.acts.size(), 2u);
    EXPECT_EQ(r.acts[0].shape, "diamond");
    EXPECT_FLOAT_EQ(r.acts[1].diamond, 1.0f);
    EXPECT_EQ(r.actOf[static_cast<size_t>(g.find("c"))], 1);
}

TEST(DepGraph, LinearStretchWarns) {
    const Graph g = graphOf(R"({"nodes":[{"id":"s","kind":"start"},{"id":"a","needs":["s"]},{"id":"b","needs":["a"]},
        {"id":"c","needs":["b"]},{"id":"d","needs":["c"]},{"id":"e","needs":["d"]},{"id":"end","kind":"goal","needs":["e"]}]})");
    const Report r = check(g);
    EXPECT_TRUE(r.ok);
    EXPECT_NE(problem(r, "linear"), nullptr) << r.text(g);
}

TEST(DepGraph, DeadNodesAndSideQuests) {
    const Graph g = graphOf(R"({"nodes":[{"id":"s","kind":"start"},{"id":"end","kind":"goal","needs":["s"]},
        {"id":"chest","label":"Chest","needs":["s"]},{"id":"fish","label":"Fishing","optional":true,"needs":["s"]},
        {"id":"ghost","label":"Ghost door","needs":["ghost2"]},{"id":"ghost2","needs":["ghost"]}]})");
    const Report r = check(g);
    EXPECT_TRUE(r.ok) << r.text(g); // a loop nothing needs is a warning, not a blocker
    const Problem* noUse = problem(r, "no-use");
    ASSERT_NE(noUse, nullptr);
    EXPECT_NE(noUse->message.find("'Chest'"), std::string::npos);
    for (const Problem& p : r.problems) EXPECT_EQ(p.message.find("Fishing"), std::string::npos) << p.message;
    EXPECT_NE(problem(r, "cycle"), nullptr);
}

TEST(DepGraph, SubPlotCoupling) {
    // Three sub-goals; one step feeds two of them.
    const Graph g = graphOf(R"({"nodes":[{"id":"s","kind":"start"},{"id":"x","needs":["s"]},{"id":"y","needs":["s"]},
        {"id":"shared","needs":["s"]},{"id":"g1","kind":"goal","needs":["x","shared"]},{"id":"g2","kind":"goal","needs":["y","shared"]},
        {"id":"g3","kind":"goal","needs":["s"]},{"id":"end","kind":"goal","needs":["g1","g2","g3"]}],"goal":"end"})");
    const Report r = check(g);
    ASSERT_EQ(r.subGoals.size(), 3u);
    ASSERT_EQ(r.shared.size(), 1u);
    EXPECT_EQ(g.node(r.shared[0]).id, "shared");
    EXPECT_GT(r.coupling, 0.1f);
}

TEST(DepGraph, DotHasEveryNodeAndColoursProblems) {
    Graph g;
    std::string error;
    ASSERT_TRUE(loadFile(sample("dungeon-broken.json"), g, &error)) << error;
    const Report r = check(g);
    const std::string dot = toDot(g, &r);
    EXPECT_EQ(dot.rfind("digraph", 0), 0u);
    for (const Node& n : g.nodes()) EXPECT_NE(dot.find("\"" + n.id + "\""), std::string::npos) << n.id;
    EXPECT_NE(dot.find("#ff8a80"), std::string::npos); // the soft-locked nodes are red
    EXPECT_NE(dot.find("cluster_act1"), std::string::npos);
}

TEST(DepGraph, BigGraphChecksFast) {
    // A generated dungeon is 10-200 nodes; 400 nodes in diamonds must still be instant.
    Graph g;
    Node s;
    s.id = "s";
    s.kind = NodeKind::Start;
    g.addNode(s);
    std::string prev = "s";
    for (int i = 0; i < 100; ++i) {
        const std::string a = "a" + std::to_string(i), b = "b" + std::to_string(i), c = "c" + std::to_string(i), j = "j" + std::to_string(i);
        for (const std::string& id : {a, b, c, j}) {
            Node n;
            n.id = id;
            n.minutes = 1.0f;
            g.addNode(n);
        }
        g.addEdge(prev, a, EdgeKind::Needs);
        g.addEdge(prev, b, EdgeKind::Needs);
        g.addEdge(prev, c, EdgeKind::Needs);
        for (const std::string& from : {a, b, c}) g.addEdge(from, j, EdgeKind::Needs);
        prev = j;
    }
    Node end;
    end.id = "end";
    end.kind = NodeKind::Goal;
    g.addNode(end);
    g.addEdge(prev, "end", EdgeKind::Needs);
    const auto t0 = std::chrono::steady_clock::now();
    const Report r = check(g);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    EXPECT_TRUE(r.ok);
    EXPECT_EQ(r.acts.size(), 100u);
    EXPECT_LT(ms, 500.0); // ~5 ms on a desktop; generous for debug and coverage builds
}

TEST(DepGraph, LuaCheckDotJsonKinds) {
    khy::ScriptVM vm;
    khy::ScriptGen gen;
    gen.bind(vm);
    ASSERT_TRUE(vm.runString(R"(
      local g = {
        goal = "boss",
        nodes = {
          { id = "start", kind = "start" },
          { id = "key", kind = "key", label = "Small key", needs = { "start" } },
          { id = "a", kind = "lock", label = "Door A", uses = { "key" } },
          { id = "b", kind = "lock", label = "Door B", uses = { "key" } },
          { id = "boss", kind = "goal", needs = { "a", "b" } },
        },
      }
      local r = dep.check(g)
      ok = tostring(r.ok)
      code = r.problems[1].code
      first = r.problems[1].nodes[1]
      g.nodes[2].count = 2
      fixed = tostring(dep.check(g).ok)
      steps = tostring(dep.check(g).critical.steps)
      dot = dep.dot(g):sub(1, 7)
      json = tostring(dep.json('{"nodes":[{"id":"s","kind":"start"}]}'):find('"start"') ~= nil)
      kinds = tostring(#dep.kinds().edges)
      bad = tostring(pcall(dep.check, { nodes = { { id = "x", kind = "wizard" } } }))
    )", "console")) << (vm.errors().empty() ? std::string() : vm.errors().back().message);
    auto str = [&](const char* name) {
        vm.pushEnv("console");
        lua_getfield(vm.state(), -1, name);
        std::string v = lua_isstring(vm.state(), -1) ? lua_tostring(vm.state(), -1) : "";
        lua_pop(vm.state(), 2);
        return v;
    };
    EXPECT_EQ(str("ok"), "false");
    EXPECT_EQ(str("code"), "used-up-twice");
    EXPECT_EQ(str("first"), "key");
    EXPECT_EQ(str("fixed"), "true");
    EXPECT_EQ(str("steps"), "4");
    EXPECT_EQ(str("dot"), "digraph");
    EXPECT_EQ(str("json"), "true");
    EXPECT_EQ(str("kinds"), "4");
    EXPECT_EQ(str("bad"), "false");
}
