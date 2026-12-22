// The editor's node graph view (khy/EditorGraph.h): where graphs come from,
// how nodes are laid out, what the mouse is on, and the canvas. Plain logic,
// no window.
#include "TestEnv.h"
#include "khy/EditorGraph.h"
#include "khy/PlayScript.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace khy;
using namespace khy::editor;

namespace {

// Every character 8 units wide, lines 16 high: easy sums.
float width8(const std::string& s) { return 8.0f * float(s.size()); }

const NodeLibrary& library() {
    static const NodeLibrary lib = graphLibrary(playApiFunctions(), playApiEvents());
    return lib;
}

std::filesystem::path tempDir(const char* name) {
    const std::filesystem::path d = khy_test::tempRoot() / "khy_editor_graph" / name;
    std::filesystem::remove_all(d);
    std::filesystem::create_directories(d);
    return d;
}

void write(const std::filesystem::path& p, const std::string& text) {
    std::filesystem::create_directories(p.parent_path());
    std::ofstream(p) << text;
}

} // namespace

TEST(EditorGraph, CanvasMapsBothWaysAndZoomsAroundTheMouse) {
    GraphCanvas c;
    c.pan = { 10.0f, -20.0f };
    c.zoom = 2.0f;
    const glm::vec2 origin{ 100.0f, 50.0f };
    const glm::vec2 p{ 33.0f, 44.0f };
    const glm::vec2 s = c.toScreen(p, origin);
    EXPECT_FLOAT_EQ(s.x, 100.0f + (33.0f + 10.0f) * 2.0f);
    const glm::vec2 back = c.toCanvas(s, origin);
    EXPECT_NEAR(back.x, p.x, 1e-4f);
    EXPECT_NEAR(back.y, p.y, 1e-4f);
    // The point under the mouse stays under it.
    c.zoomAround(3.0f, s, origin);
    EXPECT_GT(c.zoom, 2.0f);
    const glm::vec2 still = c.toScreen(p, origin);
    EXPECT_NEAR(still.x, s.x, 1e-3f);
    EXPECT_NEAR(still.y, s.y, 1e-3f);
    // And never past the limits.
    c.zoomAround(100.0f, s, origin);
    EXPECT_FLOAT_EQ(c.zoom, GraphCanvas::kMaxZoom);
    c.zoomAround(-100.0f, s, origin);
    EXPECT_FLOAT_EQ(c.zoom, GraphCanvas::kMinZoom);
}

TEST(EditorGraph, FitShowsTheWholeBoxCentredAndNeverZoomsIn) {
    GraphCanvas c;
    c.fit({ 0.0f, 0.0f }, { 2000.0f, 400.0f }, { 1000.0f, 600.0f });
    EXPECT_LT(c.zoom, 0.5f);
    const glm::vec2 lo = c.toScreen({ 0.0f, 0.0f }, {}), hi = c.toScreen({ 2000.0f, 400.0f }, {});
    EXPECT_GE(lo.x, 0.0f);
    EXPECT_LE(hi.x, 1000.0f);
    EXPECT_NEAR((lo.x + hi.x) * 0.5f, 500.0f, 1e-2f);
    EXPECT_NEAR((lo.y + hi.y) * 0.5f, 300.0f, 1e-2f);
    // A small graph is shown at its real size, not blown up.
    c.fit({ 0.0f, 0.0f }, { 100.0f, 50.0f }, { 1000.0f, 600.0f });
    EXPECT_FLOAT_EQ(c.zoom, 1.0f);
}

TEST(EditorGraph, LayoutPutsInputsLeftOutputsRightInDefinitionOrder) {
    const NodeGraph bat = playBlockRecipe("bat");
    const GraphNode* knock = nullptr;
    for (const GraphNode& n : bat.nodes)
        if (n.type == "call:play.ragdoll") knock = &n;
    ASSERT_NE(knock, nullptr);
    const NodeDef* def = library().find(knock->type);
    ASSERT_NE(def, nullptr);
    const NodeLayout l = layoutNode(bat, library(), *knock, width8, 16.0f);
    EXPECT_TRUE(l.known);
    EXPECT_EQ(l.pos, knock->pos);
    ASSERT_EQ(l.pins.size(), def->inputs.size() + def->outputs.size());
    float lastY = -1.0f;
    for (size_t i = 0; i < def->inputs.size(); ++i) {
        const PinLayout& p = l.pins[i];
        EXPECT_TRUE(p.input);
        EXPECT_EQ(p.name, def->inputs[i].name);
        EXPECT_FLOAT_EQ(p.at.x, l.pos.x);
        EXPECT_GT(p.at.y, lastY);
        EXPECT_GT(p.at.y, l.pos.y + l.header);
        EXPECT_LT(p.at.y, l.pos.y + l.size.y);
        lastY = p.at.y;
    }
    for (size_t i = 0; i < def->outputs.size(); ++i) {
        const PinLayout& p = l.pins[def->inputs.size() + i];
        EXPECT_FALSE(p.input);
        EXPECT_FLOAT_EQ(p.at.x, l.pos.x + l.size.x);
    }
    // Wide enough for its title.
    EXPECT_GE(l.size.x, width8(def->title));
}

TEST(EditorGraph, ALongDefaultInABoxMakesTheNodeWideEnoughForTheOutputBesideIt) {
    // G75: "Load a model" shows its default file in the box; the node was sized for an empty box, so the text ran over the Model output.
    const NodeLibrary game = graphLibrary({}, {});
    NodeGraph g;
    const int id = g.add("call:node.loadModel", { 0, 0 });
    const NodeDef* def = game.find("call:node.loadModel");
    ASSERT_NE(def, nullptr);
    const PinDef* file = def->input("file");
    ASSERT_NE(file, nullptr);
    ASSERT_GT(file->fallback.size(), 20u);
    const NodeLayout l = layoutNode(g, game, *g.find(id), width8, 16.0f);
    const float pad = std::round(16.0f * 0.6f), pinSpace = std::round(16.0f * 1.3f);
    const float boxWide = std::min(width8(file->fallback) + pad, std::round(16.0f * 16.0f));
    // Pin, label, the box, then the output beside it ("Model") and its pin.
    EXPECT_GE(l.size.x, pinSpace + width8("File") + pad + boxWide + 2.0f * pad + width8("Model") + pinSpace);
    // A huge typed text stops at a cap (the box shows it cut with "...") instead of making a node as wide as the text.
    g.find(id)->values["file"] = std::string(400, 'x');
    EXPECT_LT(layoutNode(g, game, *g.find(id), width8, 16.0f).size.x, 16.0f * 40.0f);
}

TEST(EditorGraph, TypedValuesWidenTheNodeAndShowOnTheirPin) {
    NodeGraph g = playBlockRecipe("bat");
    GraphNode* bonk = nullptr;
    for (GraphNode& n : g.nodes)
        if (n.type == "call:play.sound") bonk = &n;
    ASSERT_NE(bonk, nullptr);
    const float before = layoutNode(g, library(), *bonk, width8, 16.0f).size.x;
    bonk->values["name"] = std::string(60, 'x');
    const NodeLayout l = layoutNode(g, library(), *bonk, width8, 16.0f);
    EXPECT_GT(l.size.x, before);
    const PinLayout* name = findPin(l, "name", true);
    ASSERT_NE(name, nullptr);
    EXPECT_EQ(name->value, std::string(60, 'x'));
}

TEST(EditorGraph, AnUnknownNodeKeepsABoxAndThePinsItsWiresUse) {
    NodeGraph g;
    const int a = g.add("event:Hit", { 0.0f, 0.0f });
    const int b = g.add("call:nowhere.toBeFound", { 300.0f, 0.0f });
    g.links.push_back({ a, ">", b, ">" });
    g.links.push_back({ a, "target", b, "who" });
    const NodeLayout l = layoutNode(g, library(), *g.find(b), width8, 16.0f);
    EXPECT_FALSE(l.known);
    EXPECT_GT(l.size.x, 0.0f);
    EXPECT_NE(findPin(l, ">", true), nullptr);
    EXPECT_NE(findPin(l, "who", true), nullptr);
}

TEST(EditorGraph, HitTestFindsPinsBeforeNodesAndWiresLast) {
    const NodeGraph bat = playBlockRecipe("bat");
    std::vector<NodeLayout> layouts;
    layouts.reserve(bat.nodes.size());
    for (const GraphNode& n : bat.nodes) layouts.push_back(layoutNode(bat, library(), n, width8, 16.0f));
    // On a pin.
    const PinLayout& pin = layouts[1].pins.front();
    GraphHit h = hitTest(layouts, bat, pin.at + glm::vec2(1.0f, 0.0f), 6.0f);
    EXPECT_EQ(h.what, GraphHit::What::Pin);
    EXPECT_EQ(h.node, layouts[1].node);
    EXPECT_EQ(h.pin, pin.name);
    EXPECT_TRUE(h.input);
    // In the middle of a node.
    h = hitTest(layouts, bat, layouts[0].centre(), 6.0f);
    EXPECT_EQ(h.what, GraphHit::What::Node);
    EXPECT_EQ(h.node, layouts[0].node);
    // On a wire, halfway along it.
    const GraphLink& k = bat.links.front();
    const NodeLayout* from = nullptr;
    const NodeLayout* to = nullptr;
    for (const NodeLayout& l : layouts) {
        if (l.node == k.fromNode) from = &l;
        if (l.node == k.toNode) to = &l;
    }
    ASSERT_TRUE(from && to);
    const glm::vec2 mid = wirePoint(findPin(*from, k.fromPin, false)->at, findPin(*to, k.toPin, true)->at, 0.5f);
    h = hitTest(layouts, bat, mid, 6.0f);
    EXPECT_EQ(h.what, GraphHit::What::Wire);
    ASSERT_GE(h.link, 0);
    // Far away: nothing.
    h = hitTest(layouts, bat, { -5000.0f, -5000.0f }, 6.0f);
    EXPECT_EQ(h.what, GraphHit::What::None);
}

TEST(EditorGraph, WiresLeaveRightAndArriveFromTheLeft) {
    const glm::vec2 a{ 0.0f, 0.0f }, b{ 200.0f, 100.0f };
    EXPECT_EQ(wirePoint(a, b, 0.0f), a);
    EXPECT_EQ(wirePoint(a, b, 1.0f), b);
    EXPECT_GT(wirePoint(a, b, 0.05f).x, a.x);
    EXPECT_LT(wirePoint(a, b, 0.95f).x, b.x);
    EXPECT_NEAR(wireDistance(a, b, wirePoint(a, b, 0.3f)), 0.0f, 0.5f);
    EXPECT_GT(wireDistance(a, b, { 100.0f, -200.0f }), 100.0f);
}

TEST(EditorGraph, BoundsAndFreeSpot) {
    std::vector<NodeLayout> ls(2);
    ls[0].pos = { 0.0f, 0.0f };
    ls[0].size = { 100.0f, 50.0f };
    ls[1].pos = { 300.0f, 200.0f };
    ls[1].size = { 80.0f, 40.0f };
    glm::vec2 lo, hi;
    ASSERT_TRUE(graphBounds(ls, lo, hi));
    EXPECT_EQ(lo, glm::vec2(0.0f, 0.0f));
    EXPECT_EQ(hi, glm::vec2(380.0f, 240.0f));
    EXPECT_FALSE(graphBounds({}, lo, hi));
    // A new node wanted on top of the first one goes under it, clear of both.
    const glm::vec2 at = freeSpot(ls, { 10.0f, 10.0f }, { 100.0f, 50.0f });
    EXPECT_GE(at.y, 50.0f);
    EXPECT_FLOAT_EQ(at.x, 10.0f);
    // A clear spot stays where it was asked for.
    EXPECT_EQ(freeSpot(ls, { 600.0f, 0.0f }, { 50.0f, 50.0f }), glm::vec2(600.0f, 0.0f));
}

TEST(EditorGraph, SearchPutsAnExactTitleBeforeALongerOneThatStartsWithIt) {
    // G74: "Remember" is a node and "Remembered" another; typing the first in full picks it.
    const std::vector<const NodeDef*> r = searchNodes(library(), {}, "Remember", 5);
    ASSERT_FALSE(r.empty());
    EXPECT_EQ(r.front()->title, "Remember");
    const std::vector<const NodeDef*> lower = searchNodes(library(), {}, "remember", 5);
    ASSERT_FALSE(lower.empty());
    EXPECT_EQ(lower.front()->title, "Remember");
}

TEST(EditorGraph, SearchPutsTitleMatchesFirstAndFindsFunctions) {
    const std::vector<const NodeDef*> all = searchNodes(library(), {}, "", 10000);
    EXPECT_EQ(all.size(), library().nodes().size());
    const std::vector<const NodeDef*> knock = searchNodes(library(), {}, "knock", 5);
    ASSERT_FALSE(knock.empty());
    EXPECT_EQ(knock.front()->function, "play.ragdoll");
    const std::vector<const NodeDef*> byFunction = searchNodes(library(), {}, "play.ragdoll", 5);
    ASSERT_FALSE(byFunction.empty());
    EXPECT_EQ(byFunction.front()->type, "call:play.ragdoll");
    // A graph's own variables come too.
    NodeGraph g;
    GraphVariable v;
    v.name = "hits";
    ASSERT_TRUE(g.addVariable(v));
    const std::vector<NodeDef> extra = g.variableDefs();
    const std::vector<const NodeDef*> hits = searchNodes(library(), extra, "hits", 5);
    ASSERT_FALSE(hits.empty());
    EXPECT_EQ(hits.front()->type.rfind("var:", 0), 0u);
    EXPECT_TRUE(searchNodes(library(), {}, "zzqqxx", 5).empty());
}

TEST(EditorGraph, ExamplesAreThePalettesRecipes) {
    const std::vector<GraphSource> ex = exampleGraphs();
    ASSERT_GE(ex.size(), 2u);
    bool bat = false, door = false;
    for (const GraphSource& s : ex) {
        EXPECT_FALSE(s.graph.empty());
        EXPECT_FALSE(s.ownFile);
        EXPECT_FALSE(s.block.empty());
        bat |= s.block == "bat";
        door |= s.block == "door";
    }
    EXPECT_TRUE(bat);
    EXPECT_TRUE(door);
}

TEST(EditorGraph, ReadsGraphFilesScenesAndBlockFiles) {
    const std::filesystem::path dir = tempDir("files");
    // A graph file of its own.
    NodeGraph door = playBlockRecipe("door");
    write(dir / "door.graph.json", door.toJson());
    std::string error;
    std::vector<GraphSource> got = graphsInFile(dir / "door.graph.json", &error);
    ASSERT_EQ(got.size(), 1u) << error;
    EXPECT_TRUE(got[0].ownFile);
    EXPECT_EQ(got[0].graph.nodes.size(), door.nodes.size());
    EXPECT_EQ(got[0].label, "Door");
    // A scene: the level's graph, a recipe, a thing's graph.
    const std::string bat = playBlockRecipe("bat").toJson();
    write(dir / "yard.scene.json", "{ \"format\": \"khy.scene\", \"version\": 1, \"name\": \"Yard\", \"graph\": " + bat + ", \"recipes\": { \"bat\": " + bat +
                                       " }, \"objects\": [ { \"asset\": \"SM_Crate\", \"position\": [0, 0, 0], \"graph\": " + bat + " } ] }");
    got = graphsInFile(dir / "yard.scene.json", &error);
    ASSERT_EQ(got.size(), 3u) << error;
    EXPECT_EQ(got[0].label, "Level");
    EXPECT_EQ(got[1].block, "bat");
    EXPECT_TRUE(got[2].ownThing);
    EXPECT_NE(got[2].label.find("SM_Crate"), std::string::npos);
    // A palette block file with a recipe.
    write(dir / "blocks" / "bouncer.json", "{ \"id\": \"bouncer\", \"label\": \"Bouncer\", \"assets\": [\"SM_Pad\"], \"recipe\": " + bat + " }");
    EXPECT_TRUE(mayHoldGraphs(dir / "blocks" / "bouncer.json"));
    got = graphsInFile(dir / "blocks" / "bouncer.json", &error);
    ASSERT_EQ(got.size(), 1u) << error;
    EXPECT_EQ(got[0].block, "bouncer");
    EXPECT_EQ(got[0].label, "Bouncer (recipe)");
    // Not a graph: empty, and why.
    write(dir / "broken.graph.json", "{ not json");
    EXPECT_TRUE(graphsInFile(dir / "broken.graph.json", &error).empty());
    EXPECT_FALSE(error.empty());
    EXPECT_FALSE(mayHoldGraphs(dir / "notes.json"));
    EXPECT_TRUE(mayHoldGraphs(dir / "a.scene.yml"));
}

TEST(EditorGraph, LibraryKnowsPlayNodesEvenWithoutThem) {
    const NodeLibrary lib = graphLibrary({}, {});
    EXPECT_NE(lib.find("call:play.ragdoll"), nullptr);
    EXPECT_NE(lib.find("event:Hit"), nullptr);
    EXPECT_NE(lib.find("call:ai.add"), nullptr);
    // Every example compiles with it.
    for (const GraphSource& s : exampleGraphs()) {
        CompileOptions o;
        o.source = "graph:" + s.graph.name;
        o.block = s.block;
        o.toolBlock = s.toolBlock;
        const CompiledGraph c = compileGraph(s.graph, lib, o);
        EXPECT_TRUE(c.ok()) << s.label << ": " << (c.issues.empty() ? std::string() : c.issues.front().message);
    }
}

// R38: a step of a new graph, undone after its first save, must know the file, or the next save writes "name-2"; and one of a
// script graph shown over a material graph must come back as a script graph.
TEST(EditorGraph, UndoStepsKnowTheFileAndKindOfTheirGraphNow) {
    khy::editor::GraphHomes homes;
    GraphSource fresh;
    fresh.label = "New graph";
    const int a = homes.add(fresh, false);
    homes.saved(a, "game/graphs/door.graph.json");
    EXPECT_EQ(homes.source(a).file, "game/graphs/door.graph.json");
    EXPECT_TRUE(homes.source(a).ownFile);
    EXPECT_FALSE(homes.material(a));
    // Another new graph is another graph, though both are called "New graph".
    const int b = homes.add(fresh, false);
    EXPECT_FALSE(homes.same(a, b));
    EXPECT_TRUE(homes.source(b).file.empty());
    const int m = homes.add(fresh, true);
    EXPECT_TRUE(homes.material(m));
    EXPECT_FALSE(homes.same(b, m));
    // The same file opened again is the same graph: its steps go on working.
    GraphSource again = homes.source(a);
    EXPECT_TRUE(homes.same(a, homes.add(again, false)));
    EXPECT_FALSE(homes.same(a, -1)) << "nothing shown yet";
}
