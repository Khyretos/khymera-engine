#pragma once

#include "khy/NodeGraph.h"

#include <glm/glm.hpp>

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

// The editor's node graph view (phase 3, docs/EDITOR.md "The node graph
// view"): where graphs come from, how a node is laid out, what the mouse is
// on and how the canvas pans and zooms. Plain logic, no ImGui, unit-tested
// (tests/test_editor_graph.cpp); EditorGraphUi.cpp draws with it.
namespace khy::editor {

// ---------------------------------------------------------------- where graphs come from

// One graph the view can open: a level's, a thing's, a palette block's
// recipe, a graph file of its own, or a built-in example.
struct GraphSource {
    std::string label;  // "Level", "Bat (recipe)", "Thing 3: SM_Bell", "Example: Door"
    std::string file;   // where it came from ("" for an example or a new graph)
    NodeGraph graph;
    bool ownFile = false; // a .graph.json of its own: Save writes it back
    // How it compiles (CompileOptions): a palette block's recipe runs for
    // every thing of that block, a thing's graph for that one thing.
    std::string block;      // the palette block id of a recipe
    bool toolBlock = false; // that block is a tool (events it did)
    bool ownThing = false;  // one placed thing's own graph (`me` is it)
};

// Which graph an undo step belongs to, and where that graph is saved now. A step used to keep the file it was made with: undone
// after the first save it forgot the file, and the next save wrote a second one; and a script graph's step shown over a material
// graph was saved as a material (R38).
class GraphHomes {
public:
    // A graph that is opened or made: its id, for as long as the editor runs.
    int add(const GraphSource& source, bool material);
    // It was saved to `file`, its own from now on.
    void saved(int id, const std::string& file);
    // Whether two ids are the same graph: the same one, or the same graph of the same file opened again.
    bool same(int a, int b) const;
    // Where it is now (its name, file and kind of block; the graph itself is left empty).
    const GraphSource& source(int id) const { return m_homes.at(size_t(id)).source; }
    // A material graph (saved baked) or a script's.
    bool material(int id) const { return m_homes.at(size_t(id)).material; }

private:
    // Where a graph comes from: its file and kind of block, and whether it is a material.
    struct Home {
        GraphSource source;
        bool material = false;
    };
    std::vector<Home> m_homes;
};

// The node library the view offers: everything the running game's Lua
// documents, plus the play-to-make, AI, rules and orders bindings (so a
// sandbox recipe opened in another game still knows its nodes).
NodeLibrary graphLibrary(const std::vector<ApiFunction>& running, const std::vector<ApiEvent>& runningEvents);

// Every graph in a file: a `*.graph.json` (one khy.graph), a
// `*.scene.json` / `.yml` (the level's graph, each recipe, each thing's
// graph) or a palette block file (its recipe). Empty, with why in `error`,
// when it has none or doesn't read.
std::vector<GraphSource> graphsInFile(const std::filesystem::path& path, std::string* error = nullptr);
// Whether a file name looks like one graphsInFile reads.
bool mayHoldGraphs(const std::filesystem::path& path);
// The built-in recipes of the play-to-make palette (Bat, Door, ...), to look
// at and learn from.
std::vector<GraphSource> exampleGraphs();

// ---------------------------------------------------------------- the canvas

// Canvas units are UI points at zoom 1. `origin` is the view's top-left corner on screen.
struct GraphCanvas {
    glm::vec2 pan{ 0.0f }; // canvas units
    float zoom = 1.0f;
    static constexpr float kMinZoom = 0.25f, kMaxZoom = 2.5f;

    // Converts a canvas point to the screen.
    glm::vec2 toScreen(const glm::vec2& canvas, const glm::vec2& origin) const { return origin + (canvas + pan) * zoom; }
    // Converts a screen point to the canvas.
    glm::vec2 toCanvas(const glm::vec2& screen, const glm::vec2& origin) const { return (screen - origin) / zoom - pan; }
    // Wheel notches (+ in), keeping the canvas point under `screen` where it is.
    void zoomAround(float notches, const glm::vec2& screen, const glm::vec2& origin);
    // Shows the box lo..hi whole in a view of `size`, with a margin, at most at zoom 1.
    void fit(const glm::vec2& lo, const glm::vec2& hi, const glm::vec2& size);
};

// ---------------------------------------------------------------- a node's layout

// Where a pin of a node is and what it is.
struct PinLayout {
    std::string name, label, type;
    bool input = true;
    glm::vec2 at{ 0.0f };  // canvas: the pin's centre on the node's edge
    std::string value;     // inputs: what was typed for it ("" = nothing)
};

// Where a node is and how big.
struct NodeLayout {
    int node = 0;
    glm::vec2 pos{ 0.0f }, size{ 0.0f }; // canvas
    float header = 0.0f;                 // the title bar's height
    std::vector<PinLayout> pins;         // inputs first, then outputs, each in the definition's order
    bool known = true;                   // false: the library has no such node (drawn red)
    // The centre of the node.
    glm::vec2 centre() const { return pos + size * 0.5f; }
};

// Where a node's title and pins go. `textWidth` measures a line at zoom 1;
// `line` is a text line's height. A node the library doesn't know still
// gets a box (and the pins its links use), so nothing vanishes.
NodeLayout layoutNode(const NodeGraph& graph, const NodeLibrary& library, const GraphNode& node,
                      const std::function<float(const std::string&)>& textWidth, float line);

// What the mouse is on, topmost first: a pin, else a node's body, else a wire, else nothing.
struct GraphHit {
    // What kind of thing it is (None: empty canvas).
    enum class What { None, Pin, Node, Wire } what = What::None;
    int node = 0;
    std::string pin;
    bool input = false;
    int link = -1; // index into graph.links for a wire
};
// Finds what is under a point: a pin, a node or nothing.
GraphHit hitTest(const std::vector<NodeLayout>& layouts, const NodeGraph& graph, const glm::vec2& canvas, float pinRadius);

// A wire's curve from an output at `a` to an input at `b` (canvas): it
// leaves to the right and comes in from the left, like Blueprints.
glm::vec2 wirePoint(const glm::vec2& a, const glm::vec2& b, float t);
float wireDistance(const glm::vec2& a, const glm::vec2& b, const glm::vec2& p); // nearest distance, sampled
// The laid-out pin of that name on a node (an input or an output), or null.
const PinLayout* findPin(const NodeLayout& layout, const std::string& name, bool input);

// The box around every node (canvas), for "show all". False when there are none.
bool graphBounds(const std::vector<NodeLayout>& layouts, glm::vec2& lo, glm::vec2& hi);

// Where a new node goes so it doesn't land on another: `want`, moved down in steps until clear.
glm::vec2 freeSpot(const std::vector<NodeLayout>& layouts, const glm::vec2& want, const glm::vec2& size);

// Nodes of the library that match what was typed, best first (title, category, function).
std::vector<const NodeDef*> searchNodes(const NodeLibrary& library, const std::vector<NodeDef>& extra, const std::string& query, size_t limit = 40);

} // namespace khy::editor
