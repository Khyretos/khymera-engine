#pragma once

// Drawing a dependency graph (task 214, docs/EDITOR.md "Dependencies"): the editor's
// Dependencies window lays a kke::dep graph (kke/DepGraph.h) out by itself, so a maker only says
// what needs what and never drags boxes about. The graph is the truth; positions are only a view.
//
//   layOut()        the layered drawing (Sugiyama, Tagawa and Toda 1981): loops broken by
//                   turning back edges round (a depth-first walk from the start), longest-path
//                   layers left to right, a waypoint in every layer a long edge passes, then
//                   barycentre sweeps down and up (the best order kept, by crossings counted
//                   between each pair of layers), then each node pulled towards its neighbours'
//                   middle without passing the next one (straight wires where they can be).
//                   Swimlanes: the rows split into bands, one per room, player or act, and the
//                   sweeps only reorder inside a band.
//   dsm()           the dependency matrix: one row and one column per node in play order; a
//                   mark in row r, column c says r needs c. In a good order every mark sits
//                   under the diagonal; a mark above it is a loop or a need on a later step.
//   timeline()      the time view: each node's earliest start and its minutes, the critical
//                   path marked (a bar chart in time, like a Gantt chart).
//   wouldMakeCycle  the kids-mode guard: a new "needs" edge that would close a loop.
//   fixesFor/apply  one-click fixes for the checker's problems ("add a spare key", "make the
//                   door keep the key", "move the key in front of its lock").
//   fromLayout()    a generated dungeon's rooms, links, locked doors and keys as a dep graph,
//                   so the Dependencies window opens what the dungeon generator made.
//
// Read for ideas only, written anew: Sugiyama, Tagawa and Toda 1981 ("Methods for visual
// understanding of hierarchical system structures"); Gansner et al. 1993 ("A technique for
// drawing directed graphs", the network-simplex and median ideas); Eppstein's lecture notes on
// layered drawing; Steward 1981 (the design structure matrix). Plan:
// /research/puzzle-dependency-graphs.md section 5.

#include "kke/DepGraph.h"

#include <glm/vec2.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace kke::gen {
struct Layout;
}

namespace kke::dep {

// ---------------------------------------------------------------- the layered drawing

// How the drawing is split into lanes: none, by room, by player or by act.
enum class Lanes : uint8_t { None, Room, Player, Act };
// The lane kind's name.
const char* toString(Lanes lanes);

// How to lay out a graph: the lanes and how many sweeps.
struct LayoutOptions {
    Lanes lanes = Lanes::None;
    int sweeps = 12; // barycentre sweeps (down and up count as one)
    // The lanes in this order (by name; lanes it does not name follow in play order). layOut() tries orders itself to cross fewer lines
    // (task 214b); this is how it passes one to the layout it measures.
    std::vector<std::string> laneOrder{};
};

// The line of one edge: its points and whether it was drawn backwards.
struct Wire {
    int edge = -1;                 // index into graph.edges()
    std::vector<glm::vec2> points; // (layer, row) from the edge's `from` to its `to`, waypoints between
    bool reversed = false;         // drawn backwards to break a loop
};

// A laid-out graph: each node's column, row and lane, and the edges' lines.
struct Drawing {
    std::vector<int> layer;          // per node: its column (0 = leftmost)
    std::vector<float> row;          // per node: its row (0 = top), in node heights
    std::vector<int> laneOf;         // per node: its lane, -1 without lanes
    std::vector<std::string> lanes;  // lane names, top to bottom
    std::vector<float> laneTop, laneBottom; // per lane, in rows
    std::vector<Wire> wires;         // one per edge
    std::vector<int> reversed;       // edges turned round to break loops
    int layers = 0;                  // columns
    float rows = 0.0f;               // the drawing's height in rows
    int crossingsBefore = 0;         // with the first order
    int crossings = 0;               // after the sweeps
};

// Lays a graph out in columns and rows.
Drawing layOut(const Graph& graph, const LayoutOptions& options = {}, const Report* report = nullptr);
// True when `drawing` was laid out for a graph of this shape: a place for every node and a wire for no edge that is
// not there. A panel that swaps its graph checks this before it draws, so it never reads the old drawing in the new graph.
bool fits(const Graph& graph, const Drawing& drawing);
// Wires crossing between neighbouring layers in this drawing (the number the sweeps lower).
int countCrossings(const Graph& graph, const Drawing& drawing);
// The lane name a node goes in ("" for no lanes): its room (an area is its own room), its
// player or character (Node::lane), or its act (the author's, else the checker's).
std::string laneName(const Graph& graph, int node, Lanes lanes, const Report* report);

// ---------------------------------------------------------------- the matrix

// A dependency matrix: who needs whom, in an order that keeps it tidy.
struct Matrix {
    std::vector<int> order;                   // nodes, rows and columns alike
    std::vector<std::vector<uint8_t>> cell;   // [row][col]: 0 none, else 1 + EdgeKind (row needs col)
    int above = 0;                            // marks above the diagonal (loops, needs on a later step)
};
// Builds the dependency matrix of a graph.
Matrix dsm(const Graph& graph, const Report& report);

// ---------------------------------------------------------------- the time view

// One node's bar on the timeline: when it starts, how long, and whether it is critical.
struct Bar {
    float start = 0.0f;   // minutes from the start, at the earliest
    float length = 0.0f;  // its minutes (`unknown` when it has none)
    bool critical = false;
    bool shown = false;   // reached: unreached nodes get no bar
    bool guessed = false; // it had no minutes
};
// The timeline: a bar per node and the total length.
struct Timeline {
    std::vector<Bar> bars; // per node
    float total = 0.0f;    // the goal's finish
};
// Works out the timeline; `unknown` is the guess for nodes without a time.
Timeline timeline(const Graph& graph, const Report& report, float unknown = 0.25f);

// ---------------------------------------------------------------- editing

// True when a new need from -> to would close a loop: `from` can only be got after `to` (a path
// from `to` to `from`, walking ways counted as drawn). A new walking way never is one (a
// corridor goes both ways). `loop` gets the nodes from `to` round to `from`.
bool wouldMakeCycle(const Graph& graph, int from, int to, EdgeKind kind, std::vector<int>* loop = nullptr);

// Kinds of fix: add a copy, refill, keep it, do it first, and so on.
enum class FixKind : uint8_t {
    AddCopy,      // one more of an item or key ("count" + 1)
    Refill,       // the item comes back
    KeepIt,       // a "uses" edge becomes "needs" (the door keeps the key... and opens)
    DoFirst,      // the first user needs the victim first (a fixed order)
    TakeAway,     // remove one edge (a loop's need)
    MoveKey,      // the key's needs move to what the lock itself needs: in front of the lock
    AddKey,       // a new key, got before the lock, that unlocks it (instead of the keys behind it)
    Optional,     // mark the node optional (a side quest)
    OnePlayer,    // a co-op step one player can do too
    Remove,       // remove the node
};
// A suggested fix for a problem: its kind, the nodes it changes and what it does.
struct Fix {
    FixKind kind = FixKind::AddCopy;
    int problem = -1;  // index into report.problems
    int node = -1;     // the node it changes (or adds next to)
    int other = -1;    // a second node (DoFirst: the user; MoveKey/AddKey: the lock)
    int edge = -1;     // KeepIt/TakeAway: the edge
    std::string label; // plain words for the button
};
// Every fix offered for the report's problems, in problem order (a few per problem at most).
std::vector<Fix> fixesFor(const Graph& graph, const Report& report);
// Applies one; false (with `error`) when the fix no longer fits the graph.
[[nodiscard]] bool apply(Graph& graph, const Fix& fix, std::string* error = nullptr);

// The graph again without one edge or one node (and its edges); -1 keeps everything.
Graph without(const Graph& graph, int node, int edge);
// A copy with edge `edge` changed to `kind`.
Graph withEdgeKind(const Graph& graph, int edge, EdgeKind kind);
// A free id for a new node: `stem`, `stem2`, `stem3` ...
std::string freeId(const Graph& graph, const std::string& stem);

// ---------------------------------------------------------------- from a generated dungeon

// The rooms (areas, their links leads-to), the entrance (start), the boss (goal), locked doors
// (a lock per room-to-room link that goes up a key level) and keys (unlocking every lock of
// their level), chests as optional items. Empty with no rooms.
Graph fromLayout(const gen::Layout& layout);

} // namespace kke::dep
