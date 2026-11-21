// The World Blueprint view's data (task 174, kke/WorldBlueprint.h): one layout as a graph, a grid and 3D boxes,
// hand edits showing in all three, the stage slider's runs, and the kke::dep graph hook.
#include "kke/WorldBlueprint.h"
#include "kke/ai/NavMesh.h"

#include <gtest/gtest.h>

#include <set>
#include <string>

using namespace kke;
namespace wv = kke::worldview;

namespace {
gen::Result make(const std::string& name, const std::string& seed, const std::string& stopAfter = {}) {
    const gen::Generator* g = gen::registry().find(name);
    if (!g) {
        gen::Result r;
        r.error = "no generator " + name;
        return r;
    }
    gen::RunOptions o;
    o.stopAfter = stopAfter;
    return gen::run(*g, { { "seed", seed } }, o);
}
size_t count(const std::vector<wv::Box>& boxes, wv::Box::Kind kind) {
    size_t n = 0;
    for (const wv::Box& b : boxes) n += b.kind == kind;
    return n;
}
} // namespace

TEST(WorldBlueprint, GraphIsTheGeneratorsRoomsLaidOutByDepth) {
    for (const char* name : { "dungeon", "wfc" }) {
        const gen::Result r = make(name, "7");
        ASSERT_TRUE(r.ok) << name << ": " << r.error;
        wv::Graph g = wv::graphOf(r.layout);
        EXPECT_EQ(g.source, "generator");
        ASSERT_EQ(g.nodes.size(), r.layout.nodes.size()) << name;
        EXPECT_EQ(g.links.size(), r.layout.links.size()) << name;
        wv::layOut(g);
        for (const wv::GraphNode& n : g.nodes) {
            EXPECT_GE(n.at.x, 0.0f);
            EXPECT_LE(n.at.x, 1.0f);
            EXPECT_GE(n.at.y, 0.0f);
            EXPECT_LE(n.at.y, 1.0f);
        }
        // Deeper rooms stand further right.
        for (const wv::GraphNode& a : g.nodes)
            for (const wv::GraphNode& b : g.nodes)
                if (a.depth < b.depth) {
                    EXPECT_LT(a.at.x, b.at.x) << name;
                }
        // A room's own cell finds it again (the panes follow a pick).
        for (size_t i = 0; i < g.nodes.size(); ++i) {
            const int found = wv::nodeOfCell(g, g.nodes[i].cell);
            ASSERT_GE(found, 0);
            const wv::GraphNode& f = g.nodes[size_t(found)];
            EXPECT_LE(f.size.x * f.size.y, g.nodes[i].size.x * g.nodes[i].size.y) << "the smallest room holding the cell";
        }
    }
}

TEST(WorldBlueprint, AWallTakenOutShowsInTheGridThe3DAndTheGraph) {
    const gen::Result r = make("wfc", "7");
    ASSERT_TRUE(r.ok) << r.error;
    const gen::Layout& l = r.layout;
    const wv::Graph before = wv::graphOf(l);
    const std::vector<wv::Box> boxes = wv::worldBoxes(l);
    EXPECT_EQ(count(boxes, wv::Box::Kind::Wall), l.blueprint.edges.size());
    EXPECT_EQ(count(boxes, wv::Box::Kind::Item), l.blueprint.items.size());
    EXPECT_EQ(count(boxes, wv::Box::Kind::Collider) + count(boxes, wv::Box::Kind::Gate), l.colliders.size());
    EXPECT_GT(count(boxes, wv::Box::Kind::Floor), 0u);

    // A wall inside a room: taken out by hand.
    std::string key;
    int room = -1;
    for (const blueprint::Edge& e : l.blueprint.edges)
        if ((room = wv::nodeOfCell(before, e.cell)) >= 0) {
            key = e.key();
            break;
        }
    ASSERT_FALSE(key.empty());
    blueprint::Edits edits;
    ASSERT_TRUE(blueprint::edit(l.blueprint, edits, key, blueprint::Change::Remove));
    const std::vector<wv::Box> after = wv::worldBoxes(l, &edits);
    EXPECT_EQ(count(after, wv::Box::Kind::Wall), l.blueprint.edges.size() - 1) << "the 3D pane loses the wall";
    for (const wv::Box& b : after) EXPECT_NE(b.key, key);
    const wv::Graph g = wv::graphOf(l, &edits);
    EXPECT_EQ(g.nodes[size_t(room)].handEdits, 1) << "the graph marks the room the edit touched";
    // A door instead: still a box (a lower one), and counted too.
    blueprint::Edits door;
    ASSERT_TRUE(blueprint::edit(l.blueprint, door, key, blueprint::Change::Door));
    EXPECT_EQ(count(wv::worldBoxes(l, &door), wv::Box::Kind::Door), 1u);
    EXPECT_EQ(wv::graphOf(l, &door).nodes[size_t(room)].handEdits, 1);
}

TEST(WorldBlueprint, AWallOpenedBetweenTwoRoomsLinksThemInTheGraph) {
    gen::Layout l;
    l.generator = "test";
    l.width = 4;
    l.height = 2;
    l.cell = 2.0f;
    l.rows = { "....", "...." };
    gen::Node left, right;
    left.kind = right.kind = "room";
    left.size = right.size = { 2, 2 };
    right.cell = { 2, 0 };
    l.nodes = { left, right };
    l.blueprint.width = 4;
    l.blueprint.height = 2;
    l.blueprint.cell = 2.0f;
    blueprint::Edge wall;
    wall.cell = { 1, 0 };
    wall.side = blueprint::Side::East;
    l.blueprint.edges.push_back(wall);
    EXPECT_TRUE(wv::graphOf(l).links.empty());
    blueprint::Edits edits;
    ASSERT_TRUE(blueprint::edit(l.blueprint, edits, wall.key(), blueprint::Change::Remove));
    const wv::Graph g = wv::graphOf(l, &edits);
    ASSERT_EQ(g.links.size(), 1u);
    EXPECT_TRUE(g.links[0].byHand);
    EXPECT_EQ(g.nodes[0].handEdits, 1);
}

TEST(WorldBlueprint, StageSliderRunsTheGeneratorUpToAStage) {
    const gen::Generator* g = gen::registry().find("dungeon");
    ASSERT_NE(g, nullptr);
    const std::vector<std::string> names = wv::stageNames(*g);
    ASSERT_GE(names.size(), 3u);
    EXPECT_EQ(names.front(), "rooms");
    EXPECT_EQ(wv::stopAfterFor(*g, 0), "rooms");
    EXPECT_EQ(wv::stopAfterFor(*g, int(names.size()) - 1), "") << "the last stage: every stage runs";
    EXPECT_EQ(wv::stopAfterFor(*g, -1), "");
    const gen::Result rooms = make("dungeon", "7", "rooms");
    ASSERT_TRUE(rooms.ok) << rooms.error;
    EXPECT_FALSE(rooms.layout.nodes.empty());
    EXPECT_TRUE(rooms.layout.blueprint.edges.empty()) << "no walls before the dress stage";
    EXPECT_TRUE(wv::worldBoxes(rooms.layout).size() >= rooms.layout.nodes.size()) << "the rooms' floors already show";
    const gen::Result all = make("dungeon", "7");
    ASSERT_TRUE(all.ok);
    EXPECT_FALSE(all.layout.blueprint.edges.empty());
}

TEST(WorldBlueprint, NavmeshBuildsFromTheFloorsAndWalls) {
    const gen::Result r = make("dungeon", "7");
    ASSERT_TRUE(r.ok) << r.error;
    std::vector<glm::vec3> v;
    std::vector<uint32_t> idx;
    wv::navInput(wv::worldBoxes(r.layout), v, idx);
    ASSERT_FALSE(idx.empty());
    EXPECT_EQ(idx.size() % 3, 0u);
    ai::NavMesh nav;
    ai::NavMeshSettings s;
    s.cellSize = r.layout.cell / 12.0f;
    std::string why;
    ASSERT_TRUE(nav.build(v, idx, s, &why)) << why;
    EXPECT_GT(nav.polygonCount(), 0u);
    // The spawn stands on it.
    glm::vec3 on;
    EXPECT_TRUE(nav.nearestPoint(r.layout.spawn, on, { 1.0f, 2.0f, 1.0f }));
}

TEST(WorldBlueprint, DepCanSupplyTheGraph) {
    const gen::Result r = make("wfc", "7");
    ASSERT_TRUE(r.ok);
    wv::setGraphSource([](const gen::Layout&, wv::Graph& out) {
        wv::GraphNode a, b;
        a.label = "key";
        b.label = "door";
        out.nodes = { a, b };
        wv::GraphLink k;
        k.a = 0;
        k.b = 1;
        out.links = { k };
        return true;
    });
    EXPECT_TRUE(wv::hasGraphSource());
    const wv::Graph g = wv::graphOf(r.layout);
    EXPECT_EQ(g.source, "kke::dep");
    EXPECT_EQ(g.nodes.size(), 2u);
    wv::setGraphSource(nullptr);
    EXPECT_FALSE(wv::hasGraphSource());
    EXPECT_EQ(wv::graphOf(r.layout).source, "generator");
}
