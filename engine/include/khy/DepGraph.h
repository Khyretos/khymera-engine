#pragma once

// Dependency graphs for games (task 211, docs/DEPENDENCY_GRAPHS.md): what a player must do,
// get and reach before the end, as a graph the engine can check. "Can this game be finished,
// and is it fun to finish?" in one call.
//
// Nodes are the start, goals, tasks and puzzles, items and keys, locks, areas, events, story
// beats, and/or gates, and the conditions a generated room can ask for: slay N enemies, a
// weighted button, a co-op action ("minPlayers": 2, a bonus that is never required). A
// generator builds one with addNode/addEdge per room it made (Node::room names it) and keeps
// the dungeon only when check() says ok (the layered generator: rooms, then things, then
// puzzles, then this graph). An edge always points from what comes first to what comes after:
//
//   needs     B needs A (A must be done or held first)              "from": A, "to": B
//   uses      B needs A and uses it up (a small key, a bomb, rope)
//   unlocks   key A opens lock B
//   leads-to  area A leads to area B (walking; two-way unless "oneWay": true)
//
// A node is reached when every needs/uses/unlocks edge into it is met ("need": "all", the
// default) or any one is ("need": "any", and every "or" node), and, when walking edges come in,
// one of them is (you can walk in from any side). check() runs the validator:
//
//   cycle           A needs B and B needs A (Kahn's topological sort; one cycle named by DFS)
//   goal-unreached  the reachability fixpoint (as Horn clauses are solved) never reaches the goal;
//                   the message walks back to the first need nothing gives
//   never-reached   a node no order of play can reach
//   no-use          a reached node that helps nothing towards the goal (fine when "optional")
//   key-behind-lock a lock whose every key can only be got through the lock itself
//   lock-no-key     a lock nothing unlocks
//   used-up-twice   an item used up by two required things with too few copies and no refill
//   coop-required   the goal can only be reached with more than one player
//   needed-after-use an item still needed after something else used it up, in an order the
//                   player may pick (the soft lock is named: do X first and Y can't be done)
//
// and the shape and pacing numbers (analyse()): layers (puzzles "in flight" at once), the
// critical path (the shortest play time when "minutes" are given; the longest chain of steps
// otherwise), choke points (the dominators of the goal, Cooper, Harvey and Kennedy 2001) that cut
// the game into acts, a diamond score per act (bushy, not a line and not a maze), and sub-plot
// coupling (how many nodes feed more than one of the goal's sub-goals).
//
// Ideas from: Weinberg, "Journey into the DAG" (GDC 2016: layers, sub-plots, critical path);
// Gilbert, "Puzzle Dependency Charts" (Grumpy Gamer 2014: acts ending in bottlenecks, small
// diamonds); Geoff, "Puzzle Dependency Charts" (The Dreams of Gerontius 2019: an item picked up
// again is its own node, chapters as diamonds); Fonseca, "Puzzle dependency charts" (work back
// from the goal); Dormans 2010, "Adventures in Level Design" (missions apart from space); Kahn
// 1962; Cooper, Harvey and Kennedy 2001; Knuth 1977 (shortest paths in and/or graphs). Read for
// ideas only; written anew. See /research/puzzle-dependency-graphs.md sections 3 and 5.
//
// Pure CPU, no GPU, no window. Sizes are small (a dungeon is 10 to 200 nodes; 10 000 checks in
// well under a second); every pass is linear or n log n except the per-lock key check
// (one fixpoint per lock) and act widths.
//
// JSON (also YAML through khy/DataFile.h):
//   { "name": "Crypt", "goal": "boss",
//     "nodes": [ { "id": "start", "kind": "start" },
//                { "id": "key1", "kind": "key", "label": "Small key", "count": 1 },
//                { "id": "door1", "kind": "lock", "label": "Iron door", "minutes": 0.5 },
//                { "id": "boss", "kind": "goal" } ],
//     "edges": [ { "from": "key1", "to": "door1", "kind": "uses" }, ... ] }
// Nodes may also list "needs": ["a", "b"] (needs edges) instead of edges.

#include <nlohmann/json_fwd.hpp>

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace khy::dep {

// What a node is: a start, a goal, a task, a puzzle, an item, a key, a lock, an area and so on.
enum class NodeKind : uint8_t { Start, Goal, Task, Puzzle, Item, Key, Lock, Area, Event, Beat, And, Or, Slay, Button };
// How two nodes relate: needs, uses, unlocks or leads to.
enum class EdgeKind : uint8_t { Needs, Uses, Unlocks, LeadsTo };

// The node kind's name.
const char* toString(NodeKind kind);
// The edge kind's name.
const char* toString(EdgeKind kind);
// False for an unknown name. "item"/"items", "leads-to"/"leadsTo"/"leads_to" are all fine.
[[nodiscard]] bool parseNodeKind(const std::string& name, NodeKind& out);
// The same for edge kinds; false for an unknown name.
[[nodiscard]] bool parseEdgeKind(const std::string& name, EdgeKind& out);

// One node: its id, kind and label, whether one of its needs is enough, and whether it is optional.
struct Node {
    std::string id;           // unique; what edges name
    NodeKind kind = NodeKind::Task;
    std::string label;        // for people; the id when empty
    bool any = false;         // "need": "any": one of its needs is enough (Or nodes always)
    bool optional = false;    // a side quest: no warning when it helps nothing to finish
    bool refill = false;      // items: comes back (a bomb flower, a shop): never runs out
    int count = 1;            // items and keys: how many copies the game has
    float minutes = 0.0f;     // time to do it (critical path); 0 = unknown
    std::string lane;         // a character or region (swimlanes); free text
    std::string act;          // the author's own act name; free text (acts are also computed)
    std::string room;         // the room or area of a generated dungeon it stands in (the way back)
    int amount = 0;           // slay: how many enemies; button: the weight it needs (0 = one)
    int minPlayers = 1;       // a co-op action needs this many players; never required to finish
    std::vector<std::string> tags;

    // The node's name.
    const std::string& name() const { return label.empty() ? id : label; }
};

// One edge: from a node to a node, its kind, and whether it only goes one way.
struct Edge {
    int from = -1, to = -1;   // node indices: `from` comes first
    EdgeKind kind = EdgeKind::Needs;
    bool oneWay = false;      // leads-to only
    std::string label;        // a named key on the edge (notation 2 of The Dreams of Gerontius)
};

// A dependency graph: what a player must do or have before something else.
class Graph {
public:
    std::string name;

    // Adds a node; returns its index, or -1 when the id is empty or taken.
    int addNode(Node node);
    // Adds an edge between existing ids; false (with `error`) when one is missing or it loops on itself.
    bool addEdge(const std::string& from, const std::string& to, EdgeKind kind, std::string* error = nullptr);
    bool addEdge(Edge edge, std::string* error = nullptr); // the same, by node index (Edge::from/to)

    int find(const std::string& id) const; // -1 when missing
    const std::vector<Node>& nodes() const { return m_nodes; } // every node, in the order added
    const std::vector<Edge>& edges() const { return m_edges; } // every edge, in the order added
    Node& node(int index) { return m_nodes[static_cast<size_t>(index)]; } // by index (no bounds check)
    const Node& node(int index) const { return m_nodes[static_cast<size_t>(index)]; } // the same, read only
    size_t size() const { return m_nodes.size(); } // how many nodes

    // The start: the "start" node (the first one when there are several), -1 none.
    int start() const;
    // The goal: `goalId` when set, else the goal node nothing comes after (the first), -1 none.
    int goal() const;
    std::string goalId;
    // How many people play (1 to 8). Nodes with more minPlayers can't be done. check() also
    // proves the goal can be reached alone: co-op is a bonus, never a requirement.
    int players = 1;

    // Edges in and out of each node (rebuilt on demand after adds).
    const std::vector<int>& in(int node) const;
    const std::vector<int>& out(int node) const; // edge indices leaving `node`

private:
    void index() const; // builds m_in and m_out once after a change
    std::vector<Node> m_nodes;
    std::vector<Edge> m_edges;
    mutable std::vector<std::vector<int>> m_in, m_out;
    mutable bool m_indexed = false;
};

// ---------------------------------------------------------------- JSON and DOT

// Reads the format above. False with `error` naming the node or edge at fault.
[[nodiscard]] bool fromJson(const nlohmann::json& data, Graph& out, std::string* error = nullptr);
// fromJson() on a file (format from its extension, datafile::loadFile); `error` names the file.
[[nodiscard]] bool loadFile(const std::filesystem::path& file, Graph& out, std::string* error = nullptr);
// The graph in the format above (name, goal and players only when set).
nlohmann::json toJson(const Graph& graph);

struct Report;
// Graphviz text (no Graphviz linked): left to right, a shape per kind, clusters per act, the
// critical path drawn bold, problem nodes red, nodes that can't be reached grey and dashed.
// `report` may be null (no colours, no acts).
std::string toDot(const Graph& graph, const Report* report = nullptr);

// ---------------------------------------------------------------- the check

// How bad a problem is: an error, a warning or a note.
enum class Severity : uint8_t { Error, Warning, Note };
// The severity's name.
const char* toString(Severity severity);

// A problem found: how bad, a code, plain words, what to change and the nodes it is about.
struct Problem {
    Severity severity = Severity::Error;
    std::string code;         // "cycle", "goal-unreached", ... (see the top of this file)
    std::string message;      // plain words for the maker
    std::string fix;          // what to change; may be empty
    std::vector<int> nodes;   // the nodes it is about
};

// One act of the game: where it opens and closes, its nodes and how wide it is.
struct Act {
    int opens = -1;           // the choke point it starts at (the start for act 1)
    int closes = -1;          // the choke point it ends at (the goal for the last)
    std::vector<int> nodes;   // every node in it, including `closes`
    std::vector<int> widths;  // nodes per layer inside the act (between the two choke points)
    float diamond = 0.0f;     // 0 = a line or a maze, 1 = small diamonds (see analyse())
    std::string shape;        // "diamond", "linear", "single step", "too wide", "mixed"
};

// The result of checking a graph: whether it is fine, the problems, and what is reachable and helpful.
struct Report {
    bool ok = false;                  // no errors (warnings are fine)
    std::vector<Problem> problems;    // errors first, then warnings, then notes

    std::vector<uint8_t> reached;     // per node: some order of play reaches it
    std::vector<uint8_t> helps;       // per node: an ancestor of the goal (or the goal)
    std::vector<uint8_t> required;    // per node: without it the goal can't be reached
    std::vector<int> layer;           // per node: earliest step it can be done (0 = start), -1 never
    std::vector<int> widths;          // nodes per layer
    std::vector<int> order;           // one play order (reached nodes, a topological order)

    std::vector<int> critical;        // start .. goal: the chain that sets the play time
    float criticalMinutes = 0.0f;     // sum of minutes along it (0 when no minutes are given)
    int criticalSteps = 0;            // nodes along it

    std::vector<int> chokes;          // dominators of the goal, start first, goal last
    std::vector<int> actOf;           // per node: index into acts, -1 none
    std::vector<Act> acts;

    std::vector<int> subGoals;        // what the goal needs directly (or the non-final goal nodes)
    std::vector<int> shared;          // nodes that feed more than one sub-goal (not choke points)
    float coupling = 0.0f;            // shared / nodes that feed any sub-goal: 0 = stories apart

    // How many errors.
    int errors() const;
    // How many warnings.
    int warnings() const;
    // Every problem and the numbers, one per line, for a terminal.
    std::string text(const Graph& graph) const;
    nlohmann::json toJson(const Graph& graph) const; // the same as JSON: problems, order, critical path, acts (nodes by id)
};

// Runs every check and every measure.
Report check(const Graph& graph);

// The pieces, for tools and tests.
// Fixpoint reachability (ignores using up). `banned` nodes (may be empty) are never reached, nor
// are nodes that need more than `players` players (0 = graph.players).
std::vector<uint8_t> reachable(const Graph& graph, const std::vector<uint8_t>& banned = {}, int players = 0);
// Dominators over the reached part, from `start`: idom per node (-1 none; start's is itself).
std::vector<int> dominators(const Graph& graph, const std::vector<uint8_t>& reached, int start);

} // namespace khy::dep

namespace khy {
class ScriptVM;
namespace dep {
// The dep.* Lua functions (docs/api/lua/dep.yaml); ScriptGen binds them next to rulebook.*.
void bindLua(ScriptVM& vm);
} // namespace dep
} // namespace khy
