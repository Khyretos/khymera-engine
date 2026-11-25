// The Dependencies window's pure part (kke/DepLayout.h, task 214): the layered drawing, lanes,
// the matrix, the time view, the kids-mode loop guard, the one-click fixes and a generated
// dungeon as a dependency graph.
#include "kke/DepLayout.h"
#include "kke/DepScene.h"
#include "kke/Gen.h"

#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>

using namespace kke::dep;

namespace {

Graph load(const char* name) {
    Graph g;
    std::string error;
    EXPECT_TRUE(loadFile(std::filesystem::path(KKE_SOURCE_DIR) / "tools/dep/samples" / name, g, &error)) << error;
    return g;
}

Graph graphOf(const char* text) {
    Graph g;
    std::string error;
    EXPECT_TRUE(fromJson(nlohmann::json::parse(text), g, &error)) << error;
    return g;
}

bool hasCode(const Report& r, const char* code) {
    for (const Problem& p : r.problems)
        if (p.code == code) return true;
    return false;
}

} // namespace

TEST(DepLayout, LayersRunFromTheStartToTheGoal) {
    const Graph g = load("dungeon-good.json");
    const Report r = check(g);
    const Drawing d = layOut(g, {}, &r);
    ASSERT_EQ(d.layer.size(), g.size());
    EXPECT_EQ(d.layer[static_cast<size_t>(g.start())], 0);
    int last = 0;
    for (int l : d.layer) last = std::max(last, l);
    EXPECT_EQ(d.layer[static_cast<size_t>(g.goal())], last) << "the goal is the rightmost column";
    EXPECT_TRUE(d.reversed.empty()) << "the good sample has no loops of needs";
    for (const Edge& e : g.edges()) EXPECT_LT(d.layer[static_cast<size_t>(e.from)], d.layer[static_cast<size_t>(e.to)]);
    // Each wire runs from its edge's `from` to its `to` through one point per layer.
    for (const Wire& w : d.wires) {
        const Edge& e = g.edges()[static_cast<size_t>(w.edge)];
        ASSERT_GE(w.points.size(), 2u);
        EXPECT_EQ(w.points.size(), static_cast<size_t>(d.layer[static_cast<size_t>(e.to)] - d.layer[static_cast<size_t>(e.from)] + 1));
        EXPECT_FLOAT_EQ(w.points.front().y, d.row[static_cast<size_t>(e.from)]);
        EXPECT_FLOAT_EQ(w.points.back().y, d.row[static_cast<size_t>(e.to)]);
    }
    // No two nodes in one column on top of each other.
    for (size_t a = 0; a < g.size(); ++a)
        for (size_t b = a + 1; b < g.size(); ++b)
            if (d.layer[a] == d.layer[b]) {
                EXPECT_GE(std::abs(d.row[a] - d.row[b]), 0.99f) << g.node(int(a)).id << " / " << g.node(int(b)).id;
            }
}

TEST(DepLayout, SweepsTakeTheCrossingsOut) {
    // p feeds x and y, q feeds x only. The first order (breadth first, edges as listed) puts x
    // above y, so q -> x crosses p -> y; the barycentre sweep puts y first and nothing crosses.
    const Graph g = graphOf(R"({ "goal": "g", "nodes": [
        { "id": "s", "kind": "start" }, { "id": "a" }, { "id": "b" }, { "id": "p" }, { "id": "q" },
        { "id": "x" }, { "id": "y" }, { "id": "g", "kind": "goal" } ],
      "edges": [ { "from": "s", "to": "a" }, { "from": "s", "to": "b" }, { "from": "a", "to": "p" }, { "from": "b", "to": "q" },
                 { "from": "p", "to": "x" }, { "from": "p", "to": "y" }, { "from": "q", "to": "x" },
                 { "from": "x", "to": "g" }, { "from": "y", "to": "g" } ] })");
    const Drawing d = layOut(g);
    EXPECT_GT(d.crossingsBefore, 0);
    EXPECT_EQ(d.crossings, 0);
    EXPECT_EQ(countCrossings(g, d), 0);
}

TEST(DepLayout, LoopsAreDrawnWithOneEdgeTurnedRound) {
    const Graph g = graphOf(R"({ "goal": "g", "nodes": [ { "id": "s", "kind": "start" }, { "id": "a" }, { "id": "b" }, { "id": "g", "kind": "goal" } ],
      "edges": [ { "from": "s", "to": "a" }, { "from": "a", "to": "b" }, { "from": "b", "to": "a" }, { "from": "b", "to": "g" } ] })");
    const Drawing d = layOut(g);
    ASSERT_EQ(d.reversed.size(), 1u);
    const Wire& w = d.wires[static_cast<size_t>(d.reversed[0])];
    EXPECT_TRUE(w.reversed);
    EXPECT_GT(w.points.front().x, w.points.back().x) << "a turned edge is drawn right to left";
}

TEST(DepLayout, SwimlanesKeepEachRoomInItsBand) {
    const Graph g = load("dungeon-broken.json");
    const Report r = check(g);
    LayoutOptions o;
    o.lanes = Lanes::Room;
    const Drawing d = layOut(g, o, &r);
    ASSERT_GE(d.lanes.size(), 5u);
    ASSERT_EQ(d.laneTop.size(), d.lanes.size());
    for (size_t k = 1; k < d.lanes.size(); ++k) EXPECT_GE(d.laneTop[k], d.laneBottom[k - 1]) << "bands don't overlap";
    for (size_t v = 0; v < g.size(); ++v) {
        const int k = d.laneOf[v];
        ASSERT_GE(k, 0);
        EXPECT_EQ(d.lanes[static_cast<size_t>(k)], laneName(g, int(v), Lanes::Room, &r));
        EXPECT_GE(d.row[v] - 0.5f, d.laneTop[static_cast<size_t>(k)] - 1e-3f) << g.node(int(v)).id;
        EXPECT_LE(d.row[v] + 0.5f, d.laneBottom[static_cast<size_t>(k)] + 1e-3f) << g.node(int(v)).id;
    }
    // The key and the skeletons that guard it share the west ossuary's lane.
    EXPECT_EQ(d.laneOf[static_cast<size_t>(g.find("small_key"))], d.laneOf[static_cast<size_t>(g.find("west"))]);
    EXPECT_EQ(d.laneOf[static_cast<size_t>(g.find("skeletons"))], d.laneOf[static_cast<size_t>(g.find("west"))]);
}

TEST(DepLayout, MatrixHasEveryNeedUnderTheDiagonal) {
    const Graph good = load("dungeon-good.json");
    const Matrix m = dsm(good, check(good));
    ASSERT_EQ(m.order.size(), good.size());
    EXPECT_EQ(m.above, 0);
    int marks = 0;
    for (const auto& row : m.cell)
        for (uint8_t c : row) marks += c ? 1 : 0;
    EXPECT_EQ(marks, static_cast<int>(good.edges().size()));
    const Graph loop = graphOf(R"({ "goal": "g", "nodes": [ { "id": "s", "kind": "start" }, { "id": "a" }, { "id": "b" }, { "id": "g", "kind": "goal" } ],
      "edges": [ { "from": "s", "to": "a" }, { "from": "a", "to": "b" }, { "from": "b", "to": "a" }, { "from": "b", "to": "g" } ] })");
    EXPECT_GT(dsm(loop, check(loop)).above, 0) << "a loop puts a mark above the diagonal";
}

TEST(DepLayout, TimelineStartsEachStepWhenItsNeedsAreDone) {
    const Graph g = graphOf(R"({ "goal": "g", "nodes": [ { "id": "s", "kind": "start" },
        { "id": "a", "minutes": 2 }, { "id": "b", "minutes": 5 }, { "id": "c" }, { "id": "g", "kind": "goal", "minutes": 1 } ],
      "edges": [ { "from": "s", "to": "a" }, { "from": "s", "to": "b" }, { "from": "a", "to": "c" }, { "from": "b", "to": "g" }, { "from": "c", "to": "g" } ] })");
    const Report r = check(g);
    const Timeline t = timeline(g, r, 0.5f);
    const auto at = [&](const char* id) { return t.bars[static_cast<size_t>(g.find(id))]; };
    EXPECT_FLOAT_EQ(at("a").start, 0.0f);
    EXPECT_FLOAT_EQ(at("c").start, 2.0f);
    EXPECT_TRUE(at("c").guessed);
    EXPECT_FLOAT_EQ(at("c").length, 0.5f);
    EXPECT_FLOAT_EQ(at("g").start, 5.0f) << "the goal waits for its slowest need";
    EXPECT_FLOAT_EQ(t.total, 6.0f);
    EXPECT_TRUE(at("b").critical);
}

TEST(DepLayout, KidsModeRefusesALoopButNotAWalkBack) {
    const Graph g = load("dungeon-good.json");
    std::vector<int> loop;
    EXPECT_TRUE(wouldMakeCycle(g, g.goal(), g.start(), EdgeKind::Needs, &loop));
    ASSERT_GE(loop.size(), 2u);
    EXPECT_EQ(loop.front(), g.start());
    EXPECT_EQ(loop.back(), g.goal());
    EXPECT_FALSE(wouldMakeCycle(g, g.goal(), g.start(), EdgeKind::LeadsTo)) << "walking back is fine";
    EXPECT_FALSE(wouldMakeCycle(g, g.start(), g.goal(), EdgeKind::Needs));
    EXPECT_TRUE(wouldMakeCycle(g, g.start(), g.start(), EdgeKind::Needs));
}

TEST(DepLayout, OneClickFixesMakeTheBrokenSampleGreen) {
    const Graph broken = load("dungeon-broken.json");
    const Report r = check(broken);
    ASSERT_FALSE(r.ok);
    ASSERT_TRUE(hasCode(r, "used-up-twice"));
    const std::vector<Fix> fixes = fixesFor(broken, r);
    ASSERT_FALSE(fixes.empty());
    EXPECT_EQ(fixes.front().kind, FixKind::AddCopy);
    EXPECT_NE(fixes.front().label.find("spare Small key"), std::string::npos) << fixes.front().label;
    int green = 0;
    for (const Fix& f : fixes) {
        if (f.problem != fixes.front().problem) continue;
        Graph g = broken;
        std::string error;
        ASSERT_TRUE(apply(g, f, &error)) << f.label << ": " << error;
        const Report after = check(g);
        EXPECT_FALSE(hasCode(after, "used-up-twice")) << f.label << "\n" << after.text(g);
        green += after.ok ? 1 : 0;
    }
    EXPECT_GE(green, 2) << "a spare key and a key that comes back both finish the crypt";
}

TEST(DepLayout, FixesForKeysBehindLocksLoopsAndSideQuests) {
    const Graph behind = graphOf(R"({ "goal": "g", "nodes": [ { "id": "s", "kind": "start" }, { "id": "hall", "kind": "area" },
        { "id": "door", "kind": "lock" }, { "id": "vault", "kind": "area" }, { "id": "key", "kind": "key" }, { "id": "g", "kind": "goal" } ],
      "edges": [ { "from": "s", "to": "hall", "kind": "leads-to" }, { "from": "hall", "to": "door" }, { "from": "key", "to": "door", "kind": "unlocks" },
                 { "from": "door", "to": "vault", "kind": "leads-to" }, { "from": "vault", "to": "key" }, { "from": "vault", "to": "g" } ] })");
    Report r = check(behind);
    ASSERT_TRUE(hasCode(r, "key-behind-lock")) << r.text(behind);
    for (FixKind want : { FixKind::MoveKey, FixKind::AddKey }) {
        bool found = false;
        for (const Fix& f : fixesFor(behind, r)) {
            if (f.kind != want) continue;
            found = true;
            Graph g = behind;
            ASSERT_TRUE(apply(g, f));
            EXPECT_TRUE(check(g).ok) << f.label << "\n" << check(g).text(g);
        }
        EXPECT_TRUE(found);
    }

    const Graph loop = graphOf(R"({ "goal": "g", "nodes": [ { "id": "s", "kind": "start" }, { "id": "a" }, { "id": "b" }, { "id": "g", "kind": "goal" } ],
      "edges": [ { "from": "s", "to": "a" }, { "from": "a", "to": "b" }, { "from": "b", "to": "a" }, { "from": "b", "to": "g" } ] })");
    r = check(loop);
    ASSERT_TRUE(hasCode(r, "cycle"));
    bool fixed = false;
    for (const Fix& f : fixesFor(loop, r)) {
        if (f.kind != FixKind::TakeAway) continue;
        Graph g = loop;
        ASSERT_TRUE(apply(g, f));
        fixed = fixed || !hasCode(check(g), "cycle");
    }
    EXPECT_TRUE(fixed);

    const Graph side = graphOf(R"({ "goal": "g", "nodes": [ { "id": "s", "kind": "start" }, { "id": "x" }, { "id": "g", "kind": "goal" } ],
      "edges": [ { "from": "s", "to": "g" }, { "from": "s", "to": "x" } ] })");
    r = check(side);
    ASSERT_TRUE(hasCode(r, "no-use"));
    const std::vector<Fix> fs = fixesFor(side, r);
    ASSERT_EQ(fs.size(), 1u);
    EXPECT_EQ(fs[0].kind, FixKind::Optional);
    Graph g = side;
    ASSERT_TRUE(apply(g, fs[0]));
    EXPECT_FALSE(hasCode(check(g), "no-use"));
}

TEST(DepLayout, WithoutKeepsIdsAndTheGoal) {
    const Graph g = load("dungeon-good.json");
    const int victim = g.find("treasure") >= 0 ? g.find("treasure") : 1;
    const Graph less = without(g, victim, -1);
    EXPECT_EQ(less.size(), g.size() - 1);
    EXPECT_LT(less.find(g.node(victim).id), 0);
    EXPECT_EQ(less.goal() >= 0, true);
    EXPECT_EQ(freeId(g, g.node(g.start()).id), g.node(g.start()).id + "2");
    EXPECT_EQ(freeId(g, "nothing_here"), "nothing_here");
}

TEST(DepLayout, AGeneratedDungeonOpensAsADependencyGraph) {
    const kke::gen::Generator* dungeon = kke::gen::registry().find("dungeon");
    ASSERT_NE(dungeon, nullptr);
    const kke::gen::Result res = kke::gen::run(*dungeon, { { "seed", "7" }, { "rules", "zelda" } });
    ASSERT_TRUE(res.ok) << res.error;
    const Graph g = fromLayout(res.layout);
    ASSERT_GT(g.size(), res.layout.nodes.size());
    EXPECT_GE(g.start(), 0);
    EXPECT_EQ(g.node(g.goal()).id, "boss");
    int keys = 0, locks = 0;
    for (const Node& n : g.nodes()) {
        keys += n.kind == NodeKind::Key ? 1 : 0;
        locks += n.kind == NodeKind::Lock ? 1 : 0;
    }
    EXPECT_GT(keys, 0);
    EXPECT_GT(locks, 0);
    const Report r = check(g);
    EXPECT_TRUE(r.ok) << r.text(g);
    const Drawing d = layOut(g, { Lanes::Room, 12 }, &r);
    EXPECT_EQ(d.layer[static_cast<size_t>(g.start())], 0);
}

// Task 214b: the seed 7 dungeon was hard to read (33 line crossings with a lane per room) and flagged two "doesn't help" doors that
// guard a second way round to the boss. Lanes are now ordered to cross less, and a door on any way to the goal counts as helping.
TEST(DepLayout, ASeedSevenDungeonReadsAtAGlance) {
    const kke::gen::Generator* dungeon = kke::gen::registry().find("dungeon");
    ASSERT_NE(dungeon, nullptr);
    const kke::gen::Result res = kke::gen::run(*dungeon, { { "seed", "7" }, { "rules", "zelda" } });
    ASSERT_TRUE(res.ok) << res.error;
    const Graph g = fromLayout(res.layout);
    const Report r = check(g);
    EXPECT_TRUE(r.ok) << r.text(g);
    EXPECT_EQ(r.warnings(), 0) << r.text(g);
    const Drawing d = layOut(g, { Lanes::Room, 12 }, &r);
    EXPECT_LE(d.crossings, 12) << "was 33";
    LayoutOptions fixed{ Lanes::Room, 12 };
    fixed.laneOrder = d.lanes; // the order it found, laid out once: the same drawing
    EXPECT_EQ(layOut(g, fixed, &r).crossings, d.crossings);
}

TEST(DepLayout, ADoorOnASecondWayToTheGoalHelps) {
    Graph g;
    g.name = "two ways";
    auto area = [&](const char* id) {
        Node n;
        n.id = id;
        n.kind = NodeKind::Area;
        n.label = id;
        g.addNode(n);
    };
    Node s;
    s.id = "start";
    s.kind = NodeKind::Start;
    s.label = "start";
    g.addNode(s);
    area("a");
    area("b");
    area("goalroom");
    Node door;
    door.id = "door";
    door.kind = NodeKind::Lock;
    door.label = "door";
    g.addNode(door);
    Node key;
    key.id = "key";
    key.kind = NodeKind::Key;
    key.label = "key";
    g.addNode(key);
    Node goal;
    goal.id = "end";
    goal.kind = NodeKind::Goal;
    goal.label = "end";
    g.addNode(goal);
    g.goalId = "end";
    g.addEdge("start", "a", EdgeKind::LeadsTo);
    g.addEdge("a", "goalroom", EdgeKind::LeadsTo);
    g.addEdge("start", "b", EdgeKind::LeadsTo);
    g.addEdge("b", "door", EdgeKind::LeadsTo);
    g.addEdge("goalroom", "door", EdgeKind::LeadsTo); // a two-way walk drawn away from the goal room
    g.addEdge("a", "key", EdgeKind::Needs);
    g.addEdge("key", "door", EdgeKind::Unlocks);
    g.addEdge("goalroom", "end", EdgeKind::Needs);
    const Report r = check(g);
    for (const Problem& p : r.problems) EXPECT_NE(p.code, "no-use") << r.text(g);
}

// The b47 crash (U3 sweep): the Dependencies window showed the generated dungeon, then "From this scene" swapped in
// the scene's graph (a Blank project: almost nothing) and the same frame drew the dungeon's drawing over it, reading
// wires and places of nodes the new graph does not have. The window now asks fits() before it draws.
TEST(DepLayout, TheDungeonsDrawingDoesNotFitTheScenesGraph) {
    const kke::gen::Generator* dungeon = kke::gen::registry().find("dungeon");
    ASSERT_NE(dungeon, nullptr);
    const kke::gen::Result res = kke::gen::run(*dungeon, { { "seed", "7" }, { "rules", "zelda" } });
    ASSERT_TRUE(res.ok) << res.error;
    const Graph big = fromLayout(res.layout);
    const Drawing old = layOut(big);
    EXPECT_TRUE(fits(big, old));
    const Graph blank = fromScene(SceneFacts{}).graph; // what From this scene reads out of a Blank project
    EXPECT_FALSE(fits(blank, old)) << "the old drawing has " << old.wires.size() << " wires and " << old.layer.size() << " places";
    EXPECT_TRUE(fits(blank, layOut(blank)));
    // A wire to an edge that is gone does not fit either (the same nodes, no edges).
    Graph bare;
    for (const Node& n : big.nodes()) bare.addNode(n);
    ASSERT_EQ(bare.size(), big.size());
    ASSERT_FALSE(old.wires.empty());
    EXPECT_FALSE(fits(bare, old));
}
