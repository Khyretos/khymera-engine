// Game Process Model Notation: the model, the file and the validator (khy/Process.h, docs/plans/gpmn.md).
#include "khy/Process.h"

#include <gtest/gtest.h>

#include <string>
#include <utility>

using namespace khy;
using nlohmann::json;

namespace {

// A diagram from short text: nodes "id:kind" (settings filled in), edges "a>b", "a>b!" for a Recover edge.
Process make(const std::vector<std::string>& nodeSpecs, const std::vector<std::string>& edgeSpecs) {
    json nodes = json::array(), edges = json::array();
    for (const std::string& s : nodeSpecs) {
        const size_t c = s.find(':');
        const std::string id = s.substr(0, c), kind = s.substr(c + 1);
        json n = { { "id", id }, { "kind", kind } };
        ProcessKind k;
        EXPECT_TRUE(kindFromName(kind, k)) << kind;
        for (const std::string& need : requiredSettings(k)) n[need] = need == "seconds" ? json(10) : need == "count" ? json(3) : json("x");
        nodes.push_back(n);
    }
    for (std::string s : edgeSpecs) {
        const bool recover = !s.empty() && s.back() == '!';
        if (recover) s.pop_back();
        const size_t g = s.find('>');
        json e = { { "from", s.substr(0, g) }, { "to", s.substr(g + 1) } };
        if (recover) e["recover"] = true;
        edges.push_back(e);
    }
    Process p;
    std::string error;
    EXPECT_TRUE(Process::fromJson({ { "gpmn", 1 }, { "name", "t" }, { "process", { { "nodes", nodes }, { "edges", edges } } } }, p, &error)) << error;
    return p;
}

bool has(const std::vector<ProcessProblem>& v, const std::string& code) {
    for (const ProcessProblem& p : v)
        if (p.code == code) return true;
    return false;
}

} // namespace

TEST(Process, ReadsAndWritesItsFileWithTheLayoutApart) {
    const json j = json::parse(R"({
      "gpmn": 1, "name": "Break the city",
      "process": {
        "nodes": [ { "id": "s", "kind": "start" }, { "id": "d", "kind": "destroy", "percent": 50, "of": "buildings" }, { "id": "w", "kind": "win" } ],
        "edges": [ { "from": "s", "to": "d" }, { "from": "d", "to": "w" } ] },
      "layout": { "s": { "x": 0, "y": 0 }, "d": { "x": 160, "y": 20 } } })");
    Process p;
    std::string error;
    ASSERT_TRUE(Process::fromJson(j, p, &error)) << error;
    EXPECT_EQ(p.name, "Break the city");
    ASSERT_EQ(p.nodes.size(), 3u);
    EXPECT_EQ(p.nodes[1].settings["percent"], 50);
    EXPECT_FLOAT_EQ(p.layout["d"].x, 160.0f);
    EXPECT_TRUE(p.ok());
    Process again;
    ASSERT_TRUE(Process::fromJson(p.toJson(), again, &error)) << error;
    EXPECT_EQ(again.toJson(), p.toJson());
    p.layout.clear();
    EXPECT_TRUE(p.ok()) << "the layout is only a view: the game is the same without it";
}

TEST(Process, FilesThatAreNotDiagramsSayWhy) {
    Process p;
    std::string error;
    EXPECT_FALSE(Process::fromJson(json::parse("{}"), p, &error));
    EXPECT_NE(error.find("gpmn"), std::string::npos);
    EXPECT_FALSE(Process::fromJson(json::parse(R"({"gpmn": 2, "process": {}})"), p, &error));
    EXPECT_NE(error.find("newer"), std::string::npos);
    EXPECT_FALSE(Process::fromJson(json::parse(R"({"gpmn": 1, "process": {"nodes": [{"id": "a", "kind": "banana"}]}})"), p, &error));
    EXPECT_NE(error.find("banana"), std::string::npos);
    EXPECT_FALSE(Process::fromJson(json::parse(R"({"gpmn": 1, "process": {"nodes": [{"id": "a", "kind": "start"}, {"id": "a", "kind": "win"}]}})"), p, &error));
    EXPECT_NE(error.find("two nodes"), std::string::npos);
}

TEST(Process, AStraightGameIsGood) {
    const Process p = make({ "s:start", "t:timer", "w:win" }, { "s>t", "t>w" });
    EXPECT_TRUE(p.validate().empty());
}

TEST(Process, NeedsAStartAndAnEnd) {
    EXPECT_TRUE(has(make({ "t:timer", "w:win" }, { "t>w" }).validate(), "has-start"));
    EXPECT_TRUE(has(make({ "s:start", "t:timer" }, { "s>t" }).validate(), "has-end"));
    EXPECT_TRUE(has(make({ "a:start", "b:start", "w:win" }, { "a>w", "b>w" }).validate(), "has-start")) << "two starts";
}

TEST(Process, ADeadEndIsNamed) {
    EXPECT_FALSE(has(make({ "s:start", "t:timer", "w:win" }, { "s>t", "t>w" }).validate(), "path-ends"));
    const auto bad = make({ "s:start", "e:either", "u:timer", "w:win" }, { "s>e", "e>u", "e>w" }).validate();
    ASSERT_TRUE(has(bad, "path-ends"));
    for (const ProcessProblem& p : bad) {
        if (p.code == "path-ends") {
            EXPECT_EQ(p.node, "u");
        }
    }
}

TEST(Process, AnUnreachableNodeIsAWarning) {
    const auto v = make({ "s:start", "w:win", "x:timer", "y:timer" }, { "s>w", "x>y", "y>x" }).validate();
    EXPECT_TRUE(has(v, "reachable"));
}

TEST(Process, AJoinThatWaitsForAPathThatNeverArrivesIsASoftLock) {
    // An exclusive split goes one way, but the parallel join waits for both.
    const Process stuck = make({ "s:start", "e:either", "a:timer", "b:timer", "j:all", "w:win" }, { "s>e", "e>a", "e>b", "a>j", "b>j", "j>w" });
    const auto v = stuck.validate();
    ASSERT_TRUE(has(v, "sound"));
    for (const ProcessProblem& p : v) {
        if (p.code == "sound") {
            EXPECT_NE(p.message.find("'j'"), std::string::npos) << p.message;
        }
    }
    // A parallel split matches a parallel join.
    EXPECT_TRUE(make({ "s:start", "f:all", "a:timer", "b:timer", "j:all", "w:win" }, { "s>f", "f>a", "f>b", "a>j", "b>j", "j>w" }).validate().empty());
    // An exclusive split with an exclusive join is fine too.
    EXPECT_TRUE(make({ "s:start", "e:either", "a:timer", "b:timer", "j:either", "w:win" }, { "s>e", "e>a", "e>b", "a>j", "b>j", "j>w" }).validate().empty());
}

TEST(Process, ALoopWithNoWayOutCannotFinish) {
    const auto v = make({ "s:start", "e:either", "a:timer", "w:win" }, { "s>e", "e>a", "e>w", "a>a" }).validate();
    EXPECT_TRUE(has(v, "sound")) << "a token can go round a for ever and never end";
    // a loop with an exit is a game round
    EXPECT_TRUE(make({ "s:start", "j:either", "a:timer", "e:either", "w:win" }, { "s>j", "j>a", "a>e", "e>j", "e>w" }).validate().empty());
}

TEST(Process, ALoopThatNeverWaitsRepeatsInOneMoment) {
    const auto v = make({ "s:start", "d:do", "e:either", "w:win" }, { "s>d", "d>e", "e>d", "e>w" }).validate();
    EXPECT_TRUE(has(v, "finite"));
    EXPECT_FALSE(has(make({ "s:start", "d:do", "t:timer", "e:either", "w:win" }, { "s>d", "d>t", "t>e", "e>d", "e>w" }).validate(), "finite"));
}

TEST(Process, AStepThatCanFailNeedsARecoverPathThatEnds) {
    Process p = make({ "s:start", "g:defeat", "r:do", "w:win" }, { "s>g", "g>w" });
    p.nodes[1].settings["canFail"] = true;
    EXPECT_TRUE(has(p.validate(), "recoverable"));
    p.edges.push_back({ "g", "r", true, "die", "" });
    p.edges.push_back({ "r", "s", false, "", "" }); // back to the Start is not allowed: nothing leads into a Start
    EXPECT_TRUE(has(p.validate(), "path-ends"));
    p.edges.back() = { "r", "g", false, "", "" };   // retry the fight
    EXPECT_TRUE(p.validate().empty()) << p.validate().front().message;
    // a Recover path that leads nowhere is a soft lock
    Process q = make({ "s:start", "g:defeat", "r:do", "w:win" }, { "s>g", "g>w", "g>r!" });
    q.nodes[1].settings["canFail"] = true;
    EXPECT_TRUE(has(q.validate(), "path-ends"));
}

TEST(Process, ActsAreCheckedOnTheirOwn) {
    json j = json::parse(R"({"gpmn": 1, "process": {
      "nodes": [ {"id": "s", "kind": "start"}, {"id": "room", "kind": "act"}, {"id": "w", "kind": "win"},
                 {"id": "rs", "kind": "start", "parent": "room"}, {"id": "rt", "kind": "timer", "seconds": 5, "parent": "room"}, {"id": "rw", "kind": "win", "parent": "room"} ],
      "edges": [ {"from": "s", "to": "room"}, {"from": "room", "to": "w"}, {"from": "rs", "to": "rt"}, {"from": "rt", "to": "rw"} ] }})");
    Process p;
    std::string error;
    ASSERT_TRUE(Process::fromJson(j, p, &error)) << error;
    EXPECT_TRUE(p.validate().empty());
    p.edges.pop_back(); // the room's timer leads nowhere
    EXPECT_TRUE(has(p.validate(), "path-ends"));
    p.edges.push_back({ "rt", "w", false, "", "" }); // an edge out of the act
    EXPECT_TRUE(has(p.validate(), "edge-crosses-act"));
}

TEST(Process, SettingsAreChecked) {
    Process p;
    std::string error;
    ASSERT_TRUE(Process::fromJson(json::parse(R"({"gpmn": 1, "process": {
      "nodes": [ {"id": "s", "kind": "start"}, {"id": "t", "kind": "timer", "seconds": 0}, {"id": "g", "kind": "generate", "what": "city"}, {"id": "w", "kind": "win"} ],
      "edges": [ {"from": "s", "to": "t"}, {"from": "t", "to": "g"}, {"from": "g", "to": "w"} ] }})"), p, &error)) << error;
    const auto v = p.validate();
    EXPECT_TRUE(has(v, "settings-bad"));
    EXPECT_TRUE(has(v, "settings-missing")) << "a Generate step has no rule book";
}

TEST(Process, ADiagramTooBigToSearchFailsInsteadOfPassing) {
    std::vector<std::string> nodes{ "s:start", "f:all" }, edges{ "s>f" };
    for (int i = 0; i < 6; ++i) {
        nodes.push_back("a" + std::to_string(i) + ":timer");
        edges.push_back("f>a" + std::to_string(i));
        edges.push_back("a" + std::to_string(i) + ">j");
    }
    nodes.push_back("j:all");
    nodes.push_back("w:win");
    edges.push_back("j>w");
    const Process p = make(nodes, edges);
    EXPECT_TRUE(p.ok());
    EXPECT_TRUE(has(p.validate(10), "too-big"));
}

TEST(Process, ANeedsGroupIsCheckedAsADependencyGraph) {
    Process good;
    std::string error;
    const json needs = json::parse(R"({"nodes": [ {"id": "start", "kind": "start"}, {"id": "key", "kind": "key"}, {"id": "door", "kind": "lock"}, {"id": "end", "kind": "goal"} ],
      "edges": [ {"from": "start", "to": "key", "kind": "needs"}, {"from": "key", "to": "door", "kind": "unlocks"}, {"from": "door", "to": "end", "kind": "needs"} ]})");
    auto withNeeds = [&](json graph) {
        Process p = make({ "s:start", "w:win" }, {});
        ProcessNode n;
        n.id = "n";
        n.kind = ProcessKind::Needs;
        n.settings["graph"] = std::move(graph);
        p.nodes.insert(p.nodes.begin() + 1, n);
        p.edges.push_back({ "s", "n", false, "", "" });
        p.edges.push_back({ "n", "w", false, "", "" });
        return p;
    };
    EXPECT_TRUE(withNeeds(needs).validate().empty()) << (withNeeds(needs).validate().empty() ? "" : withNeeds(needs).validate().front().message);
    // a cycle: A needs B and B needs A
    const json cycle = json::parse(R"({"nodes": [ {"id": "start", "kind": "start"}, {"id": "a", "kind": "task"}, {"id": "b", "kind": "task"}, {"id": "end", "kind": "goal"} ],
      "edges": [ {"from": "a", "to": "b", "kind": "needs"}, {"from": "b", "to": "a", "kind": "needs"}, {"from": "b", "to": "end", "kind": "needs"} ]})");
    EXPECT_TRUE(has(withNeeds(cycle).validate(), "needs-ok"));
    EXPECT_TRUE(has(withNeeds(json::parse("[1]")).validate(), "needs-ok")) << "not a graph at all";
}

TEST(Process, AGenerateStepNeedsARealRuleBookAndAnotherTry) {
    auto generate = [&](json settings) {
        Process p = make({ "s:start", "g:generate", "w:win" }, { "s>g", "g>w" });
        for (auto it = settings.begin(); it != settings.end(); ++it) p.nodes[1].settings[it.key()] = *it;
        return p;
    };
    EXPECT_TRUE(generate({ { "what", "dungeon" }, { "book", "static" } }).validate().empty());
    EXPECT_TRUE(has(generate({ { "what", "dungeon" }, { "book", "no_such_book" } }).validate(), "generated-ok"));
    EXPECT_TRUE(has(generate({ { "what", "dungeon" }, { "book", "none" } }).validate(), "generated-ok")) << "'none' checks nothing";
    EXPECT_TRUE(has(generate({ { "what", "dungeon" }, { "book", "static" }, { "tries", 0 } }).validate(), "generated-ok"));
    EXPECT_TRUE(generate({ { "what", "dungeon" }, { "book", "static" }, { "tries", 5 } }).validate().empty());
}
