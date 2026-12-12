#pragma once

#include "khy/NodeGraph.h"
#include "khy/ui/Element.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <map>

#include <memory>
#include <string>
#include <vector>
#include <utility>

namespace khy {
class UiModule;
}

namespace khy::ui {

// The node graph window of play-to-make's Intermediate level
// (docs/PLAY_TO_MAKE.md), in RmlUi and styled after Drawflow
// (github.com/jerosoler/drawflow, MIT): white rounded blocks with a
// coloured head, round ports on their edges, soft curved wires, a dotted
// canvas. Drawflow is a JavaScript library, so its look (the RCSS in
// GraphEditor.cpp) and its way of working are ported, not its code.
//
// It edits one khy::NodeGraph in place; the sandbox compiles and reloads
// the graph whenever update() says it changed, so every edit is live in
// the game running behind it.
//
// Made for fingers and gamepads as much as a mouse (one finger and the
// gamepad's cursor are the mouse):
// - Blocks are added by tapping them in the list on the left (they land in
//   the middle of the view), or by dragging a wire from a port into empty
//   space, which offers only the blocks that fit it and wires them up.
// - A wire is made by dragging from a port to another; dragging from a
//   wired input picks that wire up again. Tapping a wire or a block
//   selects it and shows a round x to remove it.
// - Values change with - / + buttons and by tapping through choices, so
//   typing is rarely needed.
// - Drag the empty canvas to move around; the wheel, pinch, the zoom
//   buttons or the triggers zoom. pan()/zoom() take two-finger gestures
//   and the right stick (the sandbox routes them here).
// - Group, then tap blocks, then Make a block: they become your own block
//   (khy::NodeGraph::makeBlock), listed under My blocks. Open on it shows
//   inside, where its Start has its name; Back goes out again.
// - New block makes an empty one of your own to build from nothing; its
//   Start and End have "+ In" / "+ Out" to give it values in and out, each
//   with a type button and an x.
// - Variables (the list's top): + New variable, then each one has a name,
//   a type, a start value, "Each thing" or "Shared", and a Get and a Set
//   block to add.
class GraphEditor {
public:
    GraphEditor();
    ~GraphEditor();
    GraphEditor(const GraphEditor&) = delete;
    GraphEditor& operator=(const GraphEditor&) = delete;

    // Shows it with this UI; before the UI runs the editor stays closed.
    void attach(khy::UiModule& ui);
    // Closes the page; before the UI shuts down.
    void detach();

    // Starts editing `graph` (kept by pointer: it must outlive the edit or
    // be reopened). `title` is what it belongs to: "Bat", "Level", ...
    void open(khy::NodeGraph* graph, const khy::NodeLibrary* library, std::string title);
    void close();
    bool isOpen() const { return m_graph != nullptr; }
    // Puts its page over the others (a game's HUD that comes to the front again must not cover it).
    void raise();
    const khy::NodeGraph* graph() const { return m_graph; }

    // What the last compile said, shown on the blocks, and the Lua it made.
    void setCompiled(const khy::CompiledGraph& compiled, const std::string& shownLua);
    // A Lua error while it ran, on node `node` (0: the graph as a whole).
    void setRuntimeError(int node, const std::string& message);
    // `node` just ran: it and the wires into it light up for a moment.
    void ran(int node);
    // A value just went along the wire into `pin` of `node` (CompileOptions::
    // watch): shown on that input as "= 7" while the game plays.
    void saw(int node, const std::string& pin, const std::string& text);
    // The block ids a "What" port can be set to, in palette order.
    void setBlockChoices(std::vector<std::string> blocks) { m_blocks = std::move(blocks); }

    // One thing's own graph can be turned into plain Lua ("Write Lua"):
    // the button shows only when allowed, and update() says ToLua (and
    // closes) when it is pressed.
    void allowToLua(bool on) { m_allowToLua = on; }
    enum class Result : uint8_t { None, Changed, Moved, Closed, ToLua };
    // Once a frame. `mouse`: the pointer in window points and whether the
    // (first) button is down; drags follow it even off the window.
    // Changed: recompile and reload. Moved: only positions changed (save,
    // don't restart the graph).
    Result update(float dt, const glm::vec2& mouse, bool mouseDown);

    // Whether a point (window points) is on the editor.
    bool contains(const glm::vec2& point) const;
    void pan(const glm::vec2& deltaPoints);
    void zoom(float steps, const glm::vec2& aroundPoints); // + in, - out
    void removeSelected();
    void showAll();

    // For the wires element: what to draw.
    struct Wire { glm::vec2 a, b; glm::vec4 color; float width; };
    const std::vector<Wire>& wires() const { return m_wires; }
    glm::vec2 gridOffset() const { return m_pan; }
    float zoomLevel() const { return m_zoom; }

    // The listener's entry points (events on the document).
    void onMouseDown(Element target, const glm::vec2& px);
    void onClick(Element target);
    void onValue(Element target, const std::string& value);
    void onScroll(float delta, const glm::vec2& px);

private:
    struct PinRef { int node = 0; std::string pin; bool output = false; };
    bool pinFromElement(Element e, PinRef& out) const;
    int nodeFromElement(Element e) const;
    void heard(const ElementEvent& event); // every event on the document
    void drawWires(Mesh& mesh) const;      // the dots and the wires (<draw id="wires">)

    void rebuild();                 // the blocks, from the graph
    void rebuildList();             // the list of blocks to add, and the title
    const khy::NodeDef* def(const khy::GraphNode& n) const;
    bool visible(const khy::GraphNode& n) const; // at the level being shown
    void enter(int block);          // show inside one of the graph's own blocks (0: the graph)
    void groupPicked();             // Make a block from the picked ones
    void rebuildLua();
    void updateStatus();
    void applyTransform();
    void layoutWires();             // port positions -> wires
    glm::vec2 toWorld(const glm::vec2& px) const; // window pixels -> graph units
    glm::vec2 canvasOrigin() const;
    int addNode(const std::string& type, glm::vec2 at);
    void setValue(int node, const std::string& pin, const std::string& value);
    int hitWire(const glm::vec2& world) const;
    void openFitsMenu(const PinRef& from, const glm::vec2& world);
    void variableClick(const std::string& act, const std::string& name);
    void variableValue(const std::string& name, const std::string& field, const std::string& value);
    void blockPinClick(const std::string& act, int node, const std::string& pin);

    Document m_doc;
    const khy::UiModule* m_ui = nullptr; // window points <-> context pixels (toContext/toPoints)

    khy::NodeGraph* m_graph = nullptr;
    const khy::NodeLibrary* m_library = nullptr;
    std::string m_title;
    std::vector<std::string> m_blocks;

    // View: graph units are dp; pan in pixels.
    glm::vec2 m_pan{0.0f};
    float m_zoom = 1.0f;
    bool m_fitPending = false;
    glm::vec2 m_gridMin{0.0f}, m_gridMax{0.0f}; // the world's pixels to cover with dots
    float m_gridStep = 24.0f;

    enum class Drag : uint8_t { None, Canvas, Node, Wire };
    Drag m_drag = Drag::None;
    glm::vec2 m_dragStartPx{0.0f}, m_dragLastPx{0.0f};
    glm::vec2 m_nodeStart{0.0f};
    bool m_dragMoved = false;
    int m_dragNode = 0;
    PinRef m_dragPin;
    glm::vec2 m_mousePx{0.0f};

    int m_selectedNode = 0;
    int m_selectedLink = -1;      // index into m_graph->links

    // Your own blocks (ENG-F51): which one is shown (0: the graph), and
    // the blocks picked to make a new one.
    int m_view = 0;
    bool m_picking = false;
    std::vector<int> m_picked;
    std::string m_notice;         // why a block couldn't be made

    // A wire let go on empty canvas: the blocks that fit it.
    bool m_fitsOpen = false;
    PinRef m_fitsFrom;
    glm::vec2 m_fitsAt{0.0f};

    std::vector<khy::GraphIssue> m_issues;
    std::string m_lua;
    std::vector<int> m_lineNode;
    int m_errorNode = 0;
    std::string m_runtimeError;
    bool m_showLua = false;
    struct Lit { int node; float left; };
    std::vector<Lit> m_lit;       // nodes that just ran, and for how much longer
    std::map<std::pair<int, std::string>, std::string> m_seen; // the last value into each wired input

    std::vector<Wire> m_wires;
    bool m_changed = false, m_moved = false, m_closeAsked = false, m_needRebuild = false;
    bool m_allowToLua = false, m_toLuaAsked = false;
};

} // namespace khy::ui
