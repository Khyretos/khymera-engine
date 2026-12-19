#pragma once
// The World Blueprint view's data (task 174, docs/EDITOR.md "World Blueprint"): one generated world seen three
// ways at once, all from the same layout and its blueprint (khy/Blueprint.h, task 158-9):
//   - the graph: its rooms and the links between them (from the generator; khy::dep can supply its own, task 211),
//   - the grid plan: its cells, walls, doors and items,
//   - the 3D world: floors, walls, the colliders and the navmesh built from them.
// Pure data, no GPU and no ImGui: the editor draws it (EditorWorldBlueprintUi.cpp); tests check it.
#include "khy/Blueprint.h"
#include "khy/Gen.h"

#include <glm/glm.hpp>

#include <functional>
#include <string>
#include <vector>

namespace khy::worldview {

// One node of the world graph: its label and kind.
struct GraphNode {
    std::string label;        // "1 entrance", "4 boss"
    std::string kind;         // the generator's node kind
    int depth = 0, keyLevel = 0;
    glm::ivec2 cell{ 0 }, size{ 1 }; // its rectangle on the grid
    glm::vec2 at{ 0.0f };     // where the graph pane draws it, 0..1 both ways (layOut)
    int handEdits = 0;        // hand edits of the blueprint inside its rectangle (walls out, doors in ...)
};
// A link between two nodes and the key level that opens it.
struct GraphLink {
    int a = 0, b = 0;
    int lock = 0;        // the key level that opens it (0: open)
    bool oneWay = false, loop = false;
    bool byHand = false; // opened by a hand edit (a wall taken out between two rooms)
    std::string label;   // "key 1", "one way"
};
// The graph of a generated world: its nodes, links and where it came from.
struct Graph {
    std::vector<GraphNode> nodes;
    std::vector<GraphLink> links;
    std::string source = "generator"; // who made it: "generator", or the hook's name ("khy::dep")
};

// The hook for khy::dep (task 211): given the layout, fill the graph (nodes need cell/size for the other panes to
// follow a pick) and return true; false leaves it to the generator's own rooms and links. One hook, process-wide.
using GraphSource = std::function<bool(const gen::Layout& layout, Graph& out)>;
// Sets where the graph comes from.
void setGraphSource(GraphSource source, const std::string& name = "khy::dep");
// True when a graph source was set.
bool hasGraphSource();

// The graph of a layout, with the hand edits counted per room and links a hand edit opened.
Graph graphOf(const gen::Layout& layout, const blueprint::Edits* edits = nullptr);
// Places the nodes: depth from left to right, rooms of one depth top to bottom in grid order.
void layOut(Graph& graph);
// The node a cell belongs to (-1 none).
int nodeOfCell(const Graph& graph, glm::ivec2 cell);

// The 3D pane's boxes, in the layout's own space (metres, y up).
struct Box {
    // What the box is. The 3D pane colours doors and items apart; navInput keeps floors, walls, windows and colliders.
    enum class Kind : uint8_t { Floor, Wall, Door, Window, Collider, Gate, Item };
    Kind kind = Kind::Floor;
    glm::vec3 lo{ 0.0f }, hi{ 0.0f };
    std::string key; // the blueprint key (walls, doors, items), "" for the rest
    glm::ivec2 cell{ -1 };
};
// Floors of the open cells, the blueprint's walls and doors now (with the edits laid over), its items, the colliders.
std::vector<Box> worldBoxes(const gen::Layout& layout, const blueprint::Edits* edits = nullptr);
// What a navmesh is built from: the floors and every box that blocks (walls, doors' frames left out, colliders).
void navInput(const std::vector<Box>& boxes, std::vector<glm::vec3>& vertices, std::vector<uint32_t>& indices);

// The generator's stage names, in order (the view's stage slider), and the stopAfter for the slider at `index`:
// "" for the last stage (everything).
std::vector<std::string> stageNames(const gen::Generator& generator);
std::string stopAfterFor(const gen::Generator& generator, int index); // see stageNames

// The cell under a point on the floor (layout space x, z); (-1,-1) off the grid.
glm::ivec2 cellAt(const gen::Layout& layout, glm::vec2 xz);

} // namespace khy::worldview
