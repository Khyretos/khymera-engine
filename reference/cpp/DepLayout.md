# khy/DepLayout.h

Drawing a dependency graph (task 214, docs/EDITOR.md "Dependencies"): the editor's Dependencies window lays a khy::dep graph (khy/DepGraph.h) out by itself, so a maker only says what needs what and never drags boxes about. The graph is the truth; positions are only a view.

- `enum class Lanes : uint8_t`: How the drawing is split into lanes: none, by room, by player or by act.
- `const char* toString(Lanes lanes)`: The lane kind's name.
- `struct LayoutOptions`: How to lay out a graph: the lanes and how many sweeps.
- `struct Wire`: The line of one edge: its points and whether it was drawn backwards.
- `struct Drawing`: A laid-out graph: each node's column, row and lane, and the edges' lines.
- `Drawing layOut(const Graph& graph, const LayoutOptions& options = {}, const Report* report = nullptr)`: Lays a graph out in columns and rows.
- `bool fits(const Graph& graph, const Drawing& drawing)`: True when `drawing` was laid out for a graph of this shape: a place for every node and a wire for no edge that is not there. A panel that swaps its graph checks this before it draws, so it never reads the old drawing in the new graph.
- `int countCrossings(const Graph& graph, const Drawing& drawing)`: Wires crossing between neighbouring layers in this drawing (the number the sweeps lower).
- `std::string laneName(const Graph& graph, int node, Lanes lanes, const Report* report)`: The lane name a node goes in ("" for no lanes): its room (an area is its own room), its player or character (Node::lane), or its act (the author's, else the checker's).
- `struct Matrix`: A dependency matrix: who needs whom, in an order that keeps it tidy.
- `Matrix dsm(const Graph& graph, const Report& report)`: Builds the dependency matrix of a graph.
- `struct Bar`: One node's bar on the timeline: when it starts, how long, and whether it is critical.
- `struct Timeline`: The timeline: a bar per node and the total length.
- `Timeline timeline(const Graph& graph, const Report& report, float unknown = 0.25f)`: Works out the timeline; `unknown` is the guess for nodes without a time.
- `bool wouldMakeCycle(const Graph& graph, int from, int to, EdgeKind kind, std::vector<int>* loop = nullptr)`: True when a new need from -> to would close a loop: `from` can only be got after `to` (a path from `to` to `from`, walking ways counted as drawn). A new walking way never is one (a corridor goes both ways). `loop` gets the nodes from `to` round to `from`.
- `enum class FixKind : uint8_t`: Kinds of fix: add a copy, refill, keep it, do it first, and so on.
- `struct Fix`: A suggested fix for a problem: its kind, the nodes it changes and what it does.
- `std::vector<Fix> fixesFor(const Graph& graph, const Report& report)`: Every fix offered for the report's problems, in problem order (a few per problem at most).
- `[[nodiscard]] bool apply(Graph& graph, const Fix& fix, std::string* error = nullptr)`: Applies one; false (with `error`) when the fix no longer fits the graph.
- `Graph without(const Graph& graph, int node, int edge)`: The graph again without one edge or one node (and its edges); -1 keeps everything.
- `Graph withEdgeKind(const Graph& graph, int edge, EdgeKind kind)`: A copy with edge `edge` changed to `kind`.
- `std::string freeId(const Graph& graph, const std::string& stem)`: A free id for a new node: `stem`, `stem2`, `stem3` ...
- `Graph fromLayout(const gen::Layout& layout)`: The rooms (areas, their links leads-to), the entrance (start), the boss (goal), locked doors (a lock per room-to-room link that goes up a key level) and keys (unlocking every lock of their level), chests as optional items. Empty with no rooms.
